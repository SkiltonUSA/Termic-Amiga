#include "cli_session.h"
#include <dos/dos.h>
#include <dos/dostags.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>
static int safe_path(const char *s)
{const unsigned char *p=(const unsigned char *)s;if(!s || !*s || strlen(s)>=384)return 0;for(;*p;p++)if(*p<32 || *p=='"' || *p=='*')return 0;return 1;}
int cli_session_start(struct CliSession *s,const char *worker,const char *directory)
{
 char command[1024];BPTR input,output,lock;
 if(!safe_path(worker)||!safe_path(directory))return 0;
 lock=Lock((STRPTR)worker,ACCESS_READ);if(!lock)return 0;UnLock(lock);
 lock=Lock((STRPTR)directory,ACCESS_READ);if(!lock)return 0;UnLock(lock);
 memset(s,0,sizeof(*s));
 if(!cli_terminal_init(&s->terminal,80,25))return 0;
 s->port=CreateMsgPort();if(!s->port){cli_terminal_free(&s->terminal);return 0;}
 snprintf(s->owner,sizeof(s->owner),"TermicCLIui.%08lx",(ULONG)s->port);
 snprintf(s->server,sizeof(s->server),"TermicCLI.%08lx",(ULONG)s->port);
 strcpy(s->directory,directory);s->port->mp_Node.ln_Name=s->owner;AddPort(s->port);
 input=Open("NIL:",MODE_OLDFILE);output=Open("NIL:",MODE_NEWFILE);
 if(!input || !output){if(input)Close(input);if(output)Close(output);cli_session_dispose(s);return 0;}
 snprintf(command,sizeof(command),"\"%s\" %s %s \"%s\"",worker,s->owner,s->server,directory);
 if(SystemTags(command,SYS_Input,input,SYS_Output,output,SYS_Asynch,TRUE,TAG_DONE)==-1){Close(input);Close(output);cli_session_dispose(s);return 0;}
 s->launched=1;s->dirty=1;return 1;
}
int cli_session_send(struct CliSession *s,ULONG kind,const void *data,ULONG size,ULONG cols,ULONG rows)
{
 struct CliMessage *m;struct MsgPort *server;
 if(!s->port || s->exited || size>TERMIC_CLI_CHUNK || (size && !data) || s->pending>=16)return 0;
 m=AllocVec(sizeof(*m),MEMF_PUBLIC|MEMF_CLEAR);if(!m)return 0;
 m->message.mn_ReplyPort=s->port;m->message.mn_Length=sizeof(*m);
 m->magic=TERMIC_CLI_MAGIC;m->version=TERMIC_CLI_PROTOCOL;m->kind=kind;m->length=size;m->cols=cols;m->rows=rows;
 if(size)memcpy(m->data,data,size);
 Forbid();server=FindPort(s->server);if(server){s->pending++;PutMsg(server,&m->message);}Permit();
 if(!server){FreeVec(m);return 0;}
 if(kind==CLI_CLOSE)s->closing=1;
 return 1;
}
void cli_session_poll(struct CliSession *s)
{
 struct Message *message;struct CliMessage *m;int budget=16;
 if(!s->port)return;
 /* A chatty child gets a turn, not custody of the entire Workbench. */
 while(budget-- && (message=GetMsg(s->port))){
  m=(struct CliMessage *)message;
  if(message->mn_Node.ln_Type==NT_REPLYMSG){
   if(s->pending)s->pending--;
   if(m->result){
    s->error=m->result;
    if(m->kind==CLI_INPUT && m->length<=TERMIC_CLI_CHUNK){s->rejected_size=m->length;memcpy(s->rejected,m->data,m->length);s->rejected[m->length]=0;}
   }
   FreeVec(m);continue;
  }
  if(message->mn_Length==sizeof(*m) && m->magic==TERMIC_CLI_MAGIC && m->version==TERMIC_CLI_PROTOCOL){
   s->flags=m->flags;
   if(m->kind==CLI_OUTPUT && m->length<=sizeof(m->data)){
    if(s->output)s->output(s->output_data,m->data,m->length);
    cli_terminal_feed(&s->terminal,m->data,m->length);
    if(m->length)s->dirty=1;
   }
   if(m->kind==CLI_EXIT){s->exited=1;s->error=m->result;}
  }
  ReplyMsg(message);
 }
 /* Wait() may already have consumed the port signal. Keep queued work live
  * after yielding to MUI, even if the child sends no further messages. */
 Forbid();
 if(s->port->mp_MsgList.lh_Head->ln_Succ)
  Signal(FindTask(NULL),1UL<<s->port->mp_SigBit);
 Permit();
}
ULONG cli_session_signals(const struct CliSession *s)
{return s->port?1UL<<s->port->mp_SigBit:0;}
int cli_session_dispose(struct CliSession *s)
{
 cli_session_poll(s);
 if(s->launched && (!s->exited || s->pending))return 0;
 if(s->port){Forbid();RemPort(s->port);Permit();DeleteMsgPort(s->port);}
 cli_terminal_free(&s->terminal);memset(s,0,sizeof(*s));return 1;
}
