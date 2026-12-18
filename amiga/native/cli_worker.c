/* Persistent interactive Shell server. The console handler is an Exec task:
 * it remains responsive to UI input even while DOS starts or waits for Shell.
 * Only this executable owns the task's code; the MUI application may not unload
 * it. All DOS operations and file-handle allocation stay on the main process. */
#include "cli_protocol.h"
#include "version.h"
#include <devices/timer.h>
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <proto/timer.h>
#include <clib/alib_protos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
const char version_tag[]=TERMIC_VERSION_TAG("TermicCLI");
#ifdef __VBCC__
void _chkabort(void) { } /* Cooperative shutdown below owns Ctrl-C. */
#endif
struct Device *TimerBase;
#define INPUT_SIZE 8192
#define OUTPUT_SIZE 65536
#define WAITS 8
#define WRITES 16
struct PendingWrite {struct DosPacket *packet;ULONG offset;};
struct PendingWait {struct DosPacket *packet;struct timeval until;int infinite;};
struct Console {
 struct Task *parent,*task,*owner_task;
 struct MsgPort *port,*owner,*timer_port,*signal_port;
 struct timerequest *timer;
 struct DosPacket *read;
 struct PendingWait waits[WAITS];struct PendingWrite writes[WRITES];
 struct CliMessage event;
 ULONG wake,cols,rows;
 volatile int ready,done,started,main_returned,refs;
 int registered,timer_open,timer_pending,mode,closing,close_signalled,state_dirty,event_busy,exit_sent;
 LONG result;
 char owner_name[TERMIC_CLI_NAME],name[TERMIC_CLI_NAME],shell_name[96],io_name[96];
 unsigned char input[INPUT_SIZE],output[OUTPUT_SIZE],line[TERMIC_CLI_CHUNK];
 ULONG input_head,input_count,output_head,output_count,line_length,line_cursor;
 unsigned char history[8][TERMIC_CLI_CHUNK];ULONG history_length[8];int history_count,history_next,history_offset,escape,eof;
 unsigned char query[48];ULONG query_length;int query_state,resize_events;
};
static struct Console *c;
static void packet_reply(struct DosPacket *p,LONG value,LONG error)
{
 struct MsgPort *to=p->dp_Port;
 p->dp_Res1=value;p->dp_Res2=error;p->dp_Port=c->port;PutMsg(to,p->dp_Link);
}
static ULONG flags(void)
{
 int i,waiting=c->read!=NULL;
 /* A zero-timeout probe is not an invitation to type. */
 for(i=0;!waiting && i<WAITS;i++)waiting=c->waits[i].packet && c->waits[i].infinite;
 return (c->started && !c->closing?CLI_READY:0)|(c->mode==1?CLI_RAW:0)|
        (c->mode==2?CLI_MEDIUM:0)|(c->closing?CLI_CLOSING:0)|
        (waiting && !c->closing?CLI_WAITING:0);
}
static int input(const unsigned char *,ULONG);
static void console_queries(const unsigned char *data,ULONG size)
{
 ULONG i;unsigned char ch;char report[64];
 for(i=0;i<size;i++){
  ch=data[i];
  if(ch==0x9b){c->query_state=2;c->query_length=0;continue;}
  if(ch==27){c->query_state=1;c->query_length=0;continue;}
  if(c->query_state==1){c->query_state=ch=='['?2:0;continue;}
  if(c->query_state!=2)continue;
  if(c->query_length+1>=sizeof(c->query)){c->query_state=0;continue;}
  c->query[c->query_length++]=ch;c->query[c->query_length]=0;
  if(ch>=0x40 && ch<=0x7e){
   if(!strcmp((char *)c->query,"0 q") || !strcmp((char *)c->query," q")){
    snprintf(report,sizeof(report),"\2331;1;%lu;%lu r",c->rows,c->cols);input((const unsigned char *)report,strlen(report));
   }else if(!strcmp((char *)c->query,"12{"))c->resize_events=1;
   else if(!strcmp((char *)c->query,"12}"))c->resize_events=0;
   c->query_state=0;
  }
 }
}
static int output(const unsigned char *data,ULONG count)
{
 ULONG i;
 if(count>OUTPUT_SIZE-c->output_count)return 0;
 for(i=0;i<count;i++)c->output[(c->output_head+c->output_count+i)%OUTPUT_SIZE]=data[i];
 c->output_count+=count;console_queries(data,count);return 1;
}
static int input(const unsigned char *data,ULONG count)
{
 ULONG i;
 if(count>INPUT_SIZE-c->input_count)return 0;
 for(i=0;i<count;i++)c->input[(c->input_head+c->input_count+i)%INPUT_SIZE]=data[i];
 c->input_count+=count;return 1;
}
static void satisfy_read(void)
{
 struct DosPacket *p=c->read;ULONG n,i;
 if(!p)return;
 if(c->closing || c->eof){c->eof=0;c->read=NULL;packet_reply(p,0,0);c->state_dirty=1;return;}
 if(!c->input_count)return;
 n=c->input_count;if(n>(ULONG)p->dp_Arg3)n=p->dp_Arg3;
 if(c->mode!=1)for(i=0;i<n;i++)if(c->input[(c->input_head+i)%INPUT_SIZE]=='\n'){n=i+1;break;}
 for(i=0;i<n;i++)((unsigned char *)p->dp_Arg2)[i]=c->input[(c->input_head+i)%INPUT_SIZE];
 c->input_head=(c->input_head+n)%INPUT_SIZE;c->input_count-=n;c->read=NULL;
 packet_reply(p,n,0);c->state_dirty=1;
}
static void redraw_line(ULONG old_cursor)
{
 while(old_cursor--)output((const unsigned char *)"\b",1);
 output((const unsigned char *)"\033[K",3);output(c->line,c->line_length);
 {ULONG n=c->line_length-c->line_cursor;while(n--)output((const unsigned char *)"\b",1);}
}
static void arrow(unsigned char key)
{
 ULONG old=c->line_cursor;int slot;
 if(key=='D' && c->line_cursor){c->line_cursor--;output((const unsigned char *)"\b",1);}
 else if(key=='C' && c->line_cursor<c->line_length){output(c->line+c->line_cursor,1);c->line_cursor++;}
 else if(key=='A' || key=='B'){
  if(key=='A' && c->history_offset<c->history_count)c->history_offset++;
  if(key=='B' && c->history_offset)c->history_offset--;
  if(c->history_offset){slot=(c->history_next+8-c->history_offset)%8;strcpy((char *)c->line,(char *)c->history[slot]);}
  else c->line[0]=0;
  c->line_cursor=c->line_length=strlen((char *)c->line);redraw_line(old);
 }
}
/* Preflight the complete packet. A paste or queued field command is either
 * accepted intact or rejected before any of its bytes affect the Shell. */
static int keys_fit(const unsigned char *data,ULONG count)
{
 ULONG length=c->line_length,cursor=c->line_cursor,in=0,out=0,i,old,hist[8];
 int escape=c->escape,offset=c->history_offset,next=c->history_next,total=c->history_count,slot;
 unsigned char ch;memcpy(hist,c->history_length,sizeof(hist));
 for(i=0;i<count;i++){
  ch=data[i];
  if(escape){
   if(escape==1 && ch=='['){escape=2;continue;}
   if(ch>=0x40 && ch<=0x7e){
    if(ch=='D' && cursor){cursor--;out++;}
    else if(ch=='C' && cursor<length){cursor++;out++;}
    else if(ch=='A' || ch=='B'){
     old=cursor;if(ch=='A' && offset<total)offset++;if(ch=='B' && offset)offset--;
     slot=(next+8-offset)%8;length=cursor=offset?hist[slot]:0;out+=old+3+length;
    }
    escape=0;
   }else if(escape==1)escape=0;
  }else if(ch==27)escape=1;
  else if(ch==0x9b)escape=2;
  else if(ch=='\r' || ch=='\n'){
   in+=length+1;out++;
   if(length){hist[next]=length;next=(next+1)%8;if(total<8)total++;}
   length=cursor=offset=0;
  }else if(ch==8 || ch==127){if(cursor){old=cursor;cursor--;length--;out+=old+3+length+(length-cursor);}}
  else if(ch==21){out+=cursor+3;length=cursor=0;}
  else if(ch>=32){if(length+1>=sizeof(c->line))return 0;out+=2*(length-cursor)+1;length++;cursor++;}
  if(in>INPUT_SIZE-c->input_count || out>OUTPUT_SIZE-c->output_count)return 0;
 }
 return 1;
}
static int keys(const unsigned char *data,ULONG count)
{
 ULONG i;unsigned char ch;
 if(c->closing)return 0;
 if(c->mode==1)return input(data,count);
 /* Space for the packet plus a full recalled/edited line. Accepted input is
  * never dropped because a reader is currently between commands. */
 if(!keys_fit(data,count))return 0;
 for(i=0;i<count;i++){
  ch=data[i];
  if(c->escape){
   if(c->escape==1 && ch=='['){c->escape=2;continue;}
   if(ch>=0x40 && ch<=0x7e){arrow(ch);c->escape=0;}
   else if(c->escape==1)c->escape=0;
   continue;
  }
  if(ch==27){c->escape=1;continue;}if(ch==0x9b){c->escape=2;continue;}
  if(ch=='\r' || ch=='\n'){
   if(c->line_length){
    memcpy(c->history[c->history_next],c->line,c->line_length);c->history[c->history_next][c->line_length]=0;
    c->history_length[c->history_next]=c->line_length;
    c->history_next=(c->history_next+1)%8;if(c->history_count<8)c->history_count++;
   }
   input(c->line,c->line_length);input((const unsigned char *)"\n",1);
   c->line_length=c->line_cursor=c->history_offset=0;output((const unsigned char *)"\n",1);
  }else if(ch==4 && !c->line_length){c->eof=1;}
  else if(ch==8 || ch==127){
   if(c->line_cursor){ULONG old=c->line_cursor;
    memmove(c->line+c->line_cursor-1,c->line+c->line_cursor,c->line_length-c->line_cursor);
    c->line_cursor--;c->line_length--;redraw_line(old);
   }
  }else if(ch==21){ULONG old=c->line_cursor;c->line_length=c->line_cursor=0;redraw_line(old);}
  else if(ch>=32 && ch!=127){
   memmove(c->line+c->line_cursor+1,c->line+c->line_cursor,c->line_length-c->line_cursor);
   c->line[c->line_cursor]=ch;c->line_length++;c->line_cursor++;
   output(c->line+c->line_cursor-1,c->line_length-c->line_cursor+1);
   {ULONG back=c->line_length-c->line_cursor;while(back--)output((const unsigned char *)"\b",1);}
  }
 }
 return 1;
}
static void stop_shell(void)
{
 struct Task *shell;
 /* Resolve the owned Shell afresh; never signal a remembered, freed task. */
 Forbid();shell=FindTask(c->shell_name);if(shell)Signal(shell,SIGBREAKF_CTRL_C);Permit();
 c->input_head=c->input_count=c->line_length=c->line_cursor=c->escape=0;
 if(!c->closing){
  if(c->mode==1)input((const unsigned char *)"\003",1);
  else{input((const unsigned char *)"\n",1);output((const unsigned char *)"^C\n",3);}
 }
 if(c->closing)c->close_signalled=1;
 c->state_dirty=1;satisfy_read();
}
static void event(void)
{
 struct MsgPort *owner;ULONG n=0,i;int kind;
 if(c->event_busy || c->exit_sent)return;
 if(c->output_count){kind=CLI_OUTPUT;n=c->output_count;if(n>TERMIC_CLI_CHUNK)n=TERMIC_CLI_CHUNK;}
 else if(c->started && c->refs==0 && c->main_returned)kind=CLI_EXIT;
 else if(c->state_dirty)kind=CLI_STATE;
 else return;
 memset(&c->event,0,sizeof(c->event));c->event.magic=TERMIC_CLI_MAGIC;c->event.version=TERMIC_CLI_PROTOCOL;
 c->event.kind=kind;c->event.flags=flags();c->event.cols=c->cols;c->event.rows=c->rows;c->event.result=c->result;c->event.length=n;
 c->event.message.mn_ReplyPort=c->port;c->event.message.mn_Length=sizeof(c->event);
 for(i=0;i<n;i++)c->event.data[i]=c->output[(c->output_head+i)%OUTPUT_SIZE];
 Forbid();owner=FindPort(c->owner_name);
 if(owner==c->owner && owner->mp_SigTask==c->owner_task){c->event_busy=1;PutMsg(owner,&c->event.message);}
 Permit();
 if(c->event_busy){
  c->output_head=(c->output_head+n)%OUTPUT_SIZE;c->output_count-=n;c->state_dirty=0;
  if(kind==CLI_EXIT)c->exit_sent=1;
 }else{
  /* Owner removed its port: stop accepting input and drain output while the
   * Shell cooperatively closes. No pointer to that owner is dereferenced. */
  c->closing=1;c->output_head=c->output_count=0;c->exit_sent=1;stop_shell();
 }
}
static void pending_writes(void)
{
 struct PendingWrite *w;ULONG remaining,n;int i;
 while(c->writes[0].packet){
  w=&c->writes[0];remaining=(ULONG)w->packet->dp_Arg3-w->offset;
  n=remaining;if(n>OUTPUT_SIZE-c->output_count)n=OUTPUT_SIZE-c->output_count;
  if(c->exit_sent && !c->event_busy)n=remaining; /* disconnected owner */
  else output((const unsigned char *)w->packet->dp_Arg2+w->offset,n);
  w->offset+=n;
  if(n!=remaining)break;
  packet_reply(w->packet,w->packet->dp_Arg3,0);
  for(i=1;i<WRITES;i++)c->writes[i-1]=c->writes[i];
  memset(&c->writes[WRITES-1],0,sizeof(c->writes[0]));
 }
}
static LONG remaining(const struct timeval *until,const struct timeval *now)
{
 LONG secs=(LONG)(until->tv_secs-now->tv_secs);
 if(secs<0)return 0;if(secs>2000)return 2000000000L;
 {LONG result=secs*1000000L+(LONG)until->tv_micro-(LONG)now->tv_micro;return result>0?result:0;}
}
static void waiters(void)
{
 struct timeval now;LONG next=0,left;int i;
 GetSysTime(&now);
 for(i=0;i<WAITS;i++)if(c->waits[i].packet){
  left=c->waits[i].infinite?0:remaining(&c->waits[i].until,&now);
  if(c->input_count || c->closing || c->eof || (!left && !c->waits[i].infinite)){
   packet_reply(c->waits[i].packet,(c->input_count || c->closing || c->eof)?DOSTRUE:DOSFALSE,0);
   if(c->waits[i].infinite)c->state_dirty=1;
   c->waits[i].packet=NULL;
  }else if(left && (!next || left<next))next=left;
 }
 if(c->timer_pending){AbortIO((struct IORequest *)c->timer);WaitIO((struct IORequest *)c->timer);c->timer_pending=0;}
 if(next){c->timer->tr_node.io_Command=TR_ADDREQUEST;c->timer->tr_time.tv_secs=next/1000000;c->timer->tr_time.tv_micro=next%1000000;SendIO((struct IORequest *)c->timer);c->timer_pending=1;}
}
static void command(struct CliMessage *m)
{
 LONG result=0;
 if(m->magic!=TERMIC_CLI_MAGIC || m->version!=TERMIC_CLI_PROTOCOL || m->message.mn_ReplyPort!=c->owner || m->length>TERMIC_CLI_CHUNK)result=ERROR_BAD_NUMBER;
 else switch(m->kind){
 case CLI_INPUT:if(!keys(m->data,m->length))result=ERROR_BUFFER_OVERFLOW;break;
 case CLI_STOP:stop_shell();break;
 case CLI_RESIZE:
  if(m->cols<1 || m->cols>240 || m->rows<1 || m->rows>120)result=ERROR_BAD_NUMBER;
  else{c->cols=m->cols;c->rows=m->rows;c->state_dirty=1;
   if(c->resize_events){const char *event="\23312;0;0;0;0;0;0;0|";if(!input((const unsigned char *)event,strlen(event)))result=ERROR_BUFFER_OVERFLOW;}
  }break;
 case CLI_CLOSE:c->closing=1;stop_shell();break;
 case CLI_QUERY:c->state_dirty=1;break;
 default:result=ERROR_ACTION_NOT_KNOWN;break;
 }
 m->result=result;m->flags=flags();ReplyMsg(&m->message);
}
static void dos_packet(struct DosPacket *p)
{
 int i;struct FileHandle *file;struct timeval now;
 switch(p->dp_Type){
 case ACTION_READ:
  if(p->dp_Arg3<0)packet_reply(p,-1,ERROR_BAD_NUMBER);
  else if(!p->dp_Arg3)packet_reply(p,0,0);
  else if(c->read)packet_reply(p,-1,ERROR_OBJECT_IN_USE);
  else{c->read=p;c->state_dirty=1;}break;
 case ACTION_WRITE:
  if(p->dp_Arg3<0){packet_reply(p,-1,ERROR_BAD_NUMBER);break;}
  for(i=0;i<WRITES;i++)if(!c->writes[i].packet)break;
  if(i==WRITES)packet_reply(p,-1,ERROR_NO_FREE_STORE);
  else{c->writes[i].packet=p;c->writes[i].offset=0;}break;
 case ACTION_FINDINPUT:case ACTION_FINDOUTPUT:case ACTION_FINDUPDATE:
  file=(struct FileHandle *)BADDR(p->dp_Arg1);file->fh_Type=c->port;file->fh_Port=(struct MsgPort *)DOSTRUE;file->fh_Arg1=1;
  c->refs++;packet_reply(p,DOSTRUE,0);break;
 case ACTION_END:if(c->refs)c->refs--;packet_reply(p,DOSTRUE,0);c->state_dirty=1;Signal(c->parent,c->wake);break;
 case ACTION_SCREEN_MODE:
  if(p->dp_Arg1 < -1 || p->dp_Arg1>2)packet_reply(p,DOSFALSE,ERROR_BAD_NUMBER);
  else{c->mode=p->dp_Arg1==-1?1:p->dp_Arg1;if(c->mode!=1)c->resize_events=0;c->state_dirty=1;packet_reply(p,DOSTRUE,0);}break;
 case ACTION_WAIT_CHAR:
  if(c->input_count || !p->dp_Arg1 || c->closing || c->eof){packet_reply(p,(c->input_count || c->closing || c->eof)?DOSTRUE:DOSFALSE,0);break;}
  for(i=0;i<WAITS;i++)if(!c->waits[i].packet)break;
  if(i==WAITS){packet_reply(p,DOSFALSE,ERROR_NO_FREE_STORE);break;}
  c->waits[i].packet=p;c->waits[i].infinite=p->dp_Arg1<0;
  if(c->waits[i].infinite)c->state_dirty=1;
  GetSysTime(&now);c->waits[i].until.tv_secs=now.tv_secs+(ULONG)p->dp_Arg1/1000000;
  c->waits[i].until.tv_micro=now.tv_micro+(ULONG)p->dp_Arg1%1000000;
  if(c->waits[i].until.tv_micro>=1000000){c->waits[i].until.tv_micro-=1000000;c->waits[i].until.tv_secs++;}break;
 case ACTION_DISK_INFO:
  {struct InfoData *info=(struct InfoData *)BADDR(p->dp_Arg1);memset(info,0,sizeof(*info));info->id_DiskType=0x434f4e00UL;packet_reply(p,DOSTRUE,0);}break;
 case ACTION_UNDISK_INFO:case ACTION_FLUSH:packet_reply(p,DOSTRUE,0);break;
 case ACTION_CHANGE_SIGNAL:{struct MsgPort *old=c->signal_port;c->signal_port=(struct MsgPort *)p->dp_Arg2;packet_reply(p,DOSTRUE,(LONG)old);}break;
 case ACTION_IS_FILESYSTEM:packet_reply(p,DOSFALSE,0);break;
 case ACTION_SEEK:packet_reply(p,-1,ERROR_SEEK_ERROR);break;
 default:packet_reply(p,DOSFALSE,ERROR_ACTION_NOT_KNOWN);break;
 }
}
static void handler(void)
{
 struct Message *m;ULONG signals;
 c->port=CreateMsgPort();c->timer_port=CreateMsgPort();
 if(c->timer_port)c->timer=(struct timerequest *)CreateIORequest(c->timer_port,sizeof(*c->timer));
 if(!c->port || !c->timer || OpenDevice((STRPTR)TIMERNAME,UNIT_MICROHZ,(struct IORequest *)c->timer,0))goto finish;
 c->timer_open=1;TimerBase=(struct Device *)c->timer->tr_node.io_Device;
 c->port->mp_Node.ln_Name=c->name;
 Forbid();if(!FindPort(c->name)){AddPort(c->port);c->registered=1;}Permit();
 if(!c->registered)goto finish;
 c->ready=1;c->state_dirty=1;Signal(c->parent,c->wake);
 for(;;){
  while((m=GetMsg(c->port))){
   if(m==&c->event.message && m->mn_Node.ln_Type==NT_REPLYMSG)c->event_busy=0;
   else if(m->mn_Length==sizeof(struct CliMessage) && !m->mn_Node.ln_Name)command((struct CliMessage *)m);
   else if(m->mn_Node.ln_Name)dos_packet((struct DosPacket *)m->mn_Node.ln_Name);
   else if(m->mn_ReplyPort)ReplyMsg(m);
  }
  if(c->closing && !c->close_signalled)stop_shell();
  pending_writes();satisfy_read();waiters();event();
  if(c->started && c->refs==0 && c->main_returned && c->exit_sent && !c->event_busy)break;
  signals=(1UL<<c->port->mp_SigBit)|(1UL<<c->timer_port->mp_SigBit)|SIGBREAKF_CTRL_D;
  Wait(signals);
  if(c->timer_pending && CheckIO((struct IORequest *)c->timer)){WaitIO((struct IORequest *)c->timer);c->timer_pending=0;}
 }
finish:
 if(c->registered){Forbid();RemPort(c->port);Permit();}
 if(c->timer_pending){AbortIO((struct IORequest *)c->timer);WaitIO((struct IORequest *)c->timer);}
 if(c->timer_open)CloseDevice((struct IORequest *)c->timer);
 if(c->timer)DeleteIORequest((struct IORequest *)c->timer);
 if(c->timer_port)DeleteMsgPort(c->timer_port);
 if(c->port)DeleteMsgPort(c->port);
 c->port=NULL;
 Forbid();c->ready=1;c->done=1;Signal(c->parent,c->wake);DeleteTask(NULL);
}
static int port_name(const char *s)
{int n=0;for(;*s;s++,n++)if(!((*s>='a'&&*s<='z')||(*s>='A'&&*s<='Z')||(*s>='0'&&*s<='9')||*s=='.'||*s=='-'))return 0;return n>0 && n<TERMIC_CLI_NAME;}
static int start_failed(const char *owner_name,LONG reason)
{
 struct MsgPort *reply=CreateMsgPort(),*owner;struct CliMessage m;
 if(!reply)return 20;
 memset(&m,0,sizeof(m));m.message.mn_ReplyPort=reply;m.message.mn_Length=sizeof(m);
 m.magic=TERMIC_CLI_MAGIC;m.version=TERMIC_CLI_PROTOCOL;m.kind=CLI_EXIT;m.result=reason;
 Forbid();owner=FindPort((STRPTR)owner_name);if(owner)PutMsg(owner,&m.message);Permit();
 if(owner){WaitPort(reply);GetMsg(reply);}DeleteMsgPort(reply);return 20;
}
int main(int argc,char **argv)
{
 struct FileHandle *in=NULL,*out=NULL;BPTR directory;LONG bit,result=20;
 if(argc!=4 || !port_name(argv[1]) || !port_name(argv[2]) || strlen(argv[3])>=384)return 20;
 ((struct Process *)FindTask(NULL))->pr_WindowPtr=(APTR)-1;
 directory=Lock(argv[3],ACCESS_READ);if(!directory)return start_failed(argv[1],IoErr());
 bit=AllocSignal(-1);if(bit<0){UnLock(directory);return start_failed(argv[1],ERROR_NO_FREE_STORE);}
 c=AllocVec(sizeof(*c),MEMF_PUBLIC|MEMF_CLEAR);if(!c){FreeSignal(bit);UnLock(directory);return start_failed(argv[1],ERROR_NO_FREE_STORE);}
 strcpy(c->owner_name,argv[1]);strcpy(c->name,argv[2]);snprintf(c->shell_name,sizeof(c->shell_name),"%s.Shell",c->name);snprintf(c->io_name,sizeof(c->io_name),"%s.IO",c->name);
 c->parent=FindTask(NULL);c->wake=1UL<<bit;c->cols=80;c->rows=25;
 Forbid();c->owner=FindPort(c->owner_name);if(c->owner)c->owner_task=c->owner->mp_SigTask;Permit();
 if(!c->owner)goto cleanup;
 c->task=CreateTask(c->io_name,0,(APTR)handler,32768);if(!c->task)goto cleanup;
 while(!c->ready)Wait(c->wake);
 if(c->done)goto cleanup;
 in=AllocDosObject(DOS_FILEHANDLE,TAG_DONE);out=AllocDosObject(DOS_FILEHANDLE,TAG_DONE);
 if(in && out){
  in->fh_Type=out->fh_Type=c->port;in->fh_Port=out->fh_Port=(struct MsgPort *)DOSTRUE;in->fh_Arg1=out->fh_Arg1=1;
  Forbid();c->refs=2;c->started=1;Permit();
  result=SystemTags(NULL,SYS_Input,MKBADDR(in),SYS_Output,MKBADDR(out),SYS_Asynch,DOSTRUE,SYS_UserShell,DOSTRUE,
   NP_CurrentDir,directory,NP_ConsoleTask,c->port,NP_WindowPtr,-1,NP_Name,c->shell_name,NP_StackSize,262144,TAG_DONE);
  if(result!=-1){directory=0;in=out=NULL;}
  else{Close(MKBADDR(in));Close(MKBADDR(out));in=out=NULL;}
 }else{
  if(in)FreeDosObject(DOS_FILEHANDLE,in);if(out)FreeDosObject(DOS_FILEHANDLE,out);in=out=NULL;
  c->started=1;
 }
 c->result=result;c->main_returned=1;Signal(c->task,SIGBREAKF_CTRL_D);
 while(!c->done){
  ULONG signals=Wait(c->wake|SIGBREAKF_CTRL_C);
  if((signals&SIGBREAKF_CTRL_C) && !c->done){c->closing=1;Signal(c->task,SIGBREAKF_CTRL_D);}
 }
cleanup:
 if(!c->exit_sent && c->owner)start_failed(c->owner_name,result?result:ERROR_NO_FREE_STORE);
 if(directory)UnLock(directory);
 FreeVec(c);FreeSignal(bit);return result<0?20:result;
}
