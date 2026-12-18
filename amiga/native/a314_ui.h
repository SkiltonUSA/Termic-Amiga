/* The worker is a separate invocation of the installed binary. A stalled
 * driver must never block MUI or leave a callback into a closed application. */
#include "a314_network.h"

static char *a314_capture(const char *command)
{
    BPTR in=Open("NIL:",MODE_OLDFILE),out=Open("RAM:TermicA314.busy/output",MODE_NEWFILE);
    LONG rc=-1;
    if (in && out)
        rc=SystemTags((STRPTR)command,SYS_Input,in,SYS_Output,out,NP_StackSize,32768,
                      NP_WindowPtr,-1,TAG_DONE);
    if (in) Close(in);
    if (out) Close(out);
    return rc==0 ? read_text("RAM:TermicA314.busy/output",32768) : NULL;
}
static char *a314_profile(const char *name,char *path)
{
    snprintf(path,96,"Termic:Config/%s",name);
    if (!exists(path)) snprintf(path,96,"DEVS:NetInterfaces/%s",name);
    return read_text(path,8192);
}
static int a314_prepare(int portable)
{
    if (!portable) return 1;
    if (!exists("TF4060:a314/Devs/a314eth.device")) return 0;
    if (!exists("DEVS:a314.device")) {
        char *reply=a314_capture("C:Execute TF4060:Portable_A314 QUIET");
        if (!reply) return 0;
        free(reply);
    }
    return exists("DEVS:a314.device");
}
#define A314_REPLY "RAM:TN-%s"
static int a314_worker(char **args)
{
    struct A314Result r={A314_ERROR,"","Network worker busy. Check Shell Status."};
    char path[40],text[160];
    BPTR lock;
    if (strlen(args[0])!=1 || !strchr("012",args[0][0]) ||
        strlen(args[1])!=1 || !strchr("0123",args[1][0]) ||
        strlen(args[2])!=16 || strspn(args[2],"0123456789abcdef")!=16) return 20;
    ((struct Process *)FindTask(NULL))->pr_WindowPtr=(APTR)-1;
    snprintf(path,sizeof(path),A314_REPLY,args[2]);
    lock=CreateDir("RAM:TermicA314.busy");
    if (lock) {
        UnLock(lock);
        r=a314_network((enum A314Action)(args[0][0]-'0'),args[1][0]-'0');
        DeleteFile("RAM:TermicA314.busy/output");
        DeleteFile("RAM:TermicA314.busy");
    }
    snprintf(text,sizeof(text),"%d%s\n%s",r.state,r.address,r.note);
    if (!save_text(path,text,sizeof(text))) return 20;
    if (args[0][0]=='1') return r.state==A314_ON || r.state==A314_BUSY ? 0 : 5;
    if (args[0][0]=='2') return r.state==A314_OFF ? 0 : 5;
    return r.state==A314_ERROR ? 5 : 0;
}

enum {AN_OPEN=5550,AN_PROFILE,AN_REFRESH,AN_START,AN_STOP,AN_CLOSE};
static Object *an_window,*an_profile,*an_note,*an_address,*an_start,*an_stop,*an_refresh;
static char an_help[161];
static unsigned an_ticks;
static void a314_display(int state,const char *ip,const char *note)
{
    int running=an_reply[0]!=0;
    set(an_profile,MUIA_Disabled,running);
    set(an_refresh,MUIA_Disabled,running);
    set(an_start,MUIA_Disabled,running || state!=A314_OFF);
    set(an_stop,MUIA_Disabled,running || (state!=A314_ON && state!=A314_NO_IP));
    set(an_address,MUIA_Text_Contents,*ip?ip:"-");
    strcpy(an_help,note);
    SetAttrs(an_note,MUIA_Text_Contents,an_help,MUIA_ShortHelp,an_help,TAG_DONE);
}
static int a314_build(void)
{
    an_window=ResponsiveWindowObject,MUIA_Window_Title,"Termic: A314 Network",
        MUIA_Window_ID,MAKE_ID('T','A','N','W'),MUIA_Window_Width,490,
        WindowContents,VGroup,InnerSpacing(10,10),MUIA_Group_Spacing,7,
          Child,ColGroup(2),
            Child,label("Roadshow profile"),Child,an_profile=cycle(a314_names),
            Child,label("Amiga IPv4"),Child,an_address=elastic_label("-"),
          End,
          Child,an_note=elastic_label("Checking Roadshow..."),
          Child,label("Controls the Amiga Ethernet link to the Pi.\n"
                      "PI0: and Pi jobs are managed separately."),
          Child,HGroup,Child,an_start=form_button("Start",AN_START),
            Child,an_stop=form_button("Stop...",AN_STOP),
            Child,an_refresh=form_button("Refresh",AN_REFRESH),
            Child,form_button("Close",AN_CLOSE),End,
        End,End;
    if (!an_window) return 0;
    DoMethod(app,OM_ADDMEMBER,an_window);
    notify(an_window,MUIA_Window_CloseRequest,TRUE,AN_CLOSE);
    notify(an_profile,MUIA_Cycle_Active,MUIV_EveryTime,AN_PROFILE);
    return 1;
}
static void a314_poll(void)
{
    char *reply,*note;
    if (!*an_reply) return;
    reply=read_text(an_reply,160);
    if (!reply && ++an_ticks<60) return;
    DeleteFile(an_reply);
    *an_reply=0;
    if (reply && *reply && (note=strchr(reply,'\n'))) {
        *note++=0;
        a314_display(reply[0]-'0',reply+1,note);
    } else a314_display(A314_ERROR,"","No reply. Check Shell Status before retrying.");
    free(reply);
}
static void a314_event(ULONG id)
{
    char key[17],cmd[128];
    struct DateStamp now;
    BPTR input,output;
    ULONG profile;
    int action=A314_CHECK;
    if (id==AN_CLOSE) { set(an_window,MUIA_Window_Open,FALSE); return; }
    if (id==AN_OPEN) set(an_window,MUIA_Window_Open,TRUE);
    if (*an_reply) return;
    profile=value(an_profile,MUIA_Cycle_Active);
    if (id==AN_STOP) {
        if (value(an_stop,MUIA_Disabled) || !__termic_mui_request(MUIMasterBase,app,an_window,0,
            "Stop A314 Network?","_Stop|_Cancel",
            "Stop the selected Ethernet interface?\nThis can interrupt Pi network traffic.",NULL)) return;
        action=A314_STOP;
    } else if (id==AN_START) {
        if (value(an_start,MUIA_Disabled)) return;
        action=A314_START;
    }
    DateStamp(&now);
    snprintf(key,sizeof(key),"%08lx%08lx",(unsigned long)FindTask(NULL),
            (unsigned long)(now.ds_Minute*3000+now.ds_Tick));
    snprintf(an_reply,sizeof(an_reply),A314_REPLY,key);
    DeleteFile(an_reply);
    snprintf(cmd,sizeof(cmd),"Termic:TermicNative --a314-network %d %lu %s",action,profile,key);
    input=Open("NIL:",MODE_OLDFILE);
    output=Open("NIL:",MODE_NEWFILE);
    if (!input || !output || SystemTags(cmd,SYS_Input,input,SYS_Output,output,SYS_Asynch,TRUE,
        NP_StackSize,262144,NP_WindowPtr,-1,TAG_DONE)==-1) {
        if (input) Close(input);
        if (output) Close(output);
        *an_reply=0;
        a314_display(A314_ERROR,"","Unable to launch the network worker.");
        return;
    }
    an_ticks=0;
    a314_display(A314_ERROR,"",action==A314_START?"Starting A314...":
                 action==A314_STOP?"Checking clients before stopping...":"Checking Roadshow...");
    arm_timer();
}
