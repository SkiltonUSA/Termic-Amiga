/* Physical acceptance of the real Shell transport, independent of MUI. */
#include "../cli_protocol.h"
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <proto/exec.h>
#include <proto/dos.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static struct MsgPort *owner;
static struct CliMessage request;
static char owner_name[64],server_name[64],transcript[32768];
static int waiting,exited,failure;
static ULONG length,state;
#define CHECK(x) do{if(!(x)){failure=__LINE__;goto finish;}}while(0)
static void pump(void)
{
 struct Message *message;
 while((message=GetMsg(owner))){
  struct CliMessage *m=(struct CliMessage *)message;
  if(m==&request){waiting=0;continue;}
  if(message->mn_Length==sizeof(*m) && m->magic==TERMIC_CLI_MAGIC && m->version==TERMIC_CLI_PROTOCOL){
   state=m->flags;
   if(m->kind==CLI_OUTPUT && m->length<=sizeof(m->data) && length+m->length<sizeof(transcript)){
    memcpy(transcript+length,m->data,m->length);length+=m->length;transcript[length]=0;
   }
   if(m->kind==CLI_EXIT)exited=1;
  }
  ReplyMsg(message);
 }
}
static int wait_for(const char *text,int ticks)
{int i;for(i=0;i<ticks;i++){pump();if(strstr(transcript,text))return 1;Delay(2);}return 0;}
static int wait_twice(const char *text,int ticks)
{int i;char *p;for(i=0;i<ticks;i++){pump();p=strstr(transcript,text);if(p && strstr(p+strlen(text),text))return 1;Delay(2);}return 0;}
static int send(ULONG kind,const char *text,ULONG cols,ULONG rows)
{
 struct MsgPort *server;int i;
 if(waiting)return 0;
 memset(&request,0,sizeof(request));request.message.mn_ReplyPort=owner;request.message.mn_Length=sizeof(request);
 request.magic=TERMIC_CLI_MAGIC;request.version=TERMIC_CLI_PROTOCOL;request.kind=kind;request.cols=cols;request.rows=rows;
 if(text){request.length=strlen(text);if(request.length>sizeof(request.data))return 0;memcpy(request.data,text,request.length);}
 Forbid();server=FindPort(server_name);if(server){waiting=1;PutMsg(server,&request.message);}Permit();
 if(!server)return 0;
 for(i=0;i<200 && waiting;i++){pump();Delay(1);}
 return !waiting && request.result==0;
}
int main(int argc,char **argv)
{
 char command[1024],path[512],oversize[1025];BPTR log;int i;ULONG checkpoint;
 if(argc==2 && !strcmp(argv[1],"--raw")){
  char bytes[3];LONG count;int good;
  if(!SetMode(Input(),1))return 20;
  PutStr("RAW_READY\n");Flush(Output());
  count=Read(Input(),bytes,3);
  good=count==3 && !memcmp(bytes,"xyz",3) && !WaitForChar(Input(),100000);
  SetMode(Input(),0);PutStr(good?"RAW_PASS\n":"RAW_FAIL\n");return good?0:20;
 }
 if(argc!=3 || !strstr(argv[2],"/Acceptance/") || strlen(argv[1])>384 || strlen(argv[2])>384)return 20;
 ((struct Process *)FindTask(NULL))->pr_WindowPtr=(APTR)-1;
 owner=CreateMsgPort();if(!owner)return 20;
 sprintf(owner_name,"TermicCLItest.%08lx",(ULONG)owner);sprintf(server_name,"TermicCLI.%08lx",(ULONG)owner);
 owner->mp_Node.ln_Name=owner_name;AddPort(owner);
 snprintf(command,sizeof(command),"Run >NIL: <NIL: %s %s %s %s",argv[1],owner_name,server_name,argv[2]);
 CHECK(SystemTags(command,TAG_DONE)==0);
 for(i=0;i<200 && !(state&CLI_READY);i++){pump();Delay(2);}
 CHECK(state&CLI_READY);
 memset(oversize,'X',1024);oversize[1024]=0;
 CHECK(!send(CLI_INPUT,oversize,0,0));
 CHECK(!send(CLI_RESIZE,NULL,241,12));CHECK(!send(999,NULL,0,0));
 CHECK(send(CLI_INPUT,"Set termicprobe SESSION_OK\n",0,0));
 CHECK(send(CLI_INPUT,"Echo ${termicprobe}\n",0,0));
 CHECK(wait_for("\nSESSION_OK",200));
 CHECK(send(CLI_INPUT,"Echo LINE_EDIXX\b\bT_OK\n",0,0));CHECK(wait_for("\nLINE_EDIT_OK",200));
 CHECK(send(CLI_INPUT,"Echo CURSOR_X\033[DO\033[C\n",0,0));CHECK(wait_for("\nCURSOR_OX",200));
 CHECK(send(CLI_INPUT,"\033[A\n",0,0));
 CHECK(send(CLI_INPUT,"Ask QUESTION_MARKER\n",0,0));CHECK(wait_for("QUESTION_MARKER",200));
 CHECK(send(CLI_INPUT,"y\n",0,0));CHECK(send(CLI_INPUT,"Echo ASK_DONE\n",0,0));CHECK(wait_for("\nASK_DONE",200));
 CHECK(send(CLI_INPUT,"MakeDir child\n",0,0));CHECK(send(CLI_INPUT,"CD child\n",0,0));CHECK(send(CLI_INPUT,"CD\n",0,0));
 snprintf(path,sizeof(path),"%s/child",argv[2]);CHECK(wait_for(path,200));
 CHECK(send(CLI_RESIZE,NULL,40,12));CHECK(send(CLI_RESIZE,NULL,120,40));
 CHECK(send(CLI_INPUT,"Wait 30\n",0,0));Delay(25);CHECK(send(CLI_STOP,NULL,0,0));
 CHECK(send(CLI_INPUT,"Echo STOP_DONE\n",0,0));CHECK(wait_twice("STOP_DONE",200));
 snprintf(command,sizeof(command),"%s/SessionCheck --raw\n",argv[2]);CHECK(send(CLI_INPUT,command,0,0));
 CHECK(wait_for("RAW_READY",200));CHECK(state&CLI_RAW);CHECK(send(CLI_INPUT,"xyz",0,0));CHECK(wait_for("RAW_PASS",200));
 CHECK(send(CLI_INPUT,"Termic:Tools/MicroPython/micropython\n",0,0));CHECK(wait_for(">>> ",500));
 CHECK(send(CLI_INPUT,"print(6 * 7)\n",0,0));CHECK(wait_for("\n42",200));
 CHECK(send(CLI_INPUT,"\004",0,0));Delay(25);
 CHECK(send(CLI_INPUT,"Echo REPL_DONE\n",0,0));CHECK(wait_twice("REPL_DONE",200));
 checkpoint=length;
 CHECK(send(CLI_INPUT,"C:Pi python3 -q\n",0,0));
 for(i=0;i<500;i++){pump();if(strstr(transcript+checkpoint,">>> "))break;Delay(2);}CHECK(i<500);
 CHECK(send(CLI_INPUT,"import sys; print('PI_PYTHON_OK', sys.version.split()[0])\n",0,0));CHECK(wait_twice("PI_PYTHON_OK",200));
 CHECK(send(CLI_RESIZE,NULL,40,12));Delay(25);
 CHECK(send(CLI_INPUT,"import os; print(os.get_terminal_size())\n",0,0));CHECK(wait_for("columns=39, lines=12",200));
 CHECK(send(CLI_INPUT,"import time; time.sleep(30)\n",0,0));Delay(25);CHECK(send(CLI_STOP,NULL,0,0));CHECK(wait_for("KeyboardInterrupt",200));
 CHECK(send(CLI_INPUT,"\004",0,0));Delay(25);
 CHECK(send(CLI_INPUT,"Echo PI_DONE\n",0,0));CHECK(wait_twice("PI_DONE",200));
 CHECK(send(CLI_INPUT,"EndCLI\n",0,0));
 for(i=0;i<200 && !exited;i++){pump();Delay(2);}CHECK(exited);
finish:
 if(!exited){
  if(!waiting)send(CLI_CLOSE,NULL,0,0);
  for(i=0;i<250 && !exited;i++){pump();Delay(2);}
 }
 snprintf(path,sizeof(path),"%s/session.log",argv[2]);log=Open(path,MODE_NEWFILE);if(log){Write(log,transcript,length);Close(log);}
 snprintf(path,sizeof(path),"%s/session.result",argv[2]);log=Open(path,MODE_NEWFILE);if(log){FPrintf(log,failure?"FAIL line=%ld exited=%ld\n":"PASS exited=%ld\n",failure?(LONG)failure:(LONG)exited,(LONG)exited);Close(log);}
 /* Keep the reply port alive for every message still owned by the worker. */
 while(!exited || waiting){pump();Delay(10);}
 Forbid();RemPort(owner);Permit();DeleteMsgPort(owner);return failure?20:0;
}
