/* Real scheduler/worker/Stop acceptance; only private fixture drawers. */
static char fixture_queue[384],fixture_agent[384];
#define QUEUE_FILE fixture_queue
#define TERMIC_AGENT_EXEC fixture_agent
#define TERMIC_RELAY_ROOT "TPTestRelay:Relay"
#define TERMIC_APP_BASE "TERMICRACECHECK"
#define TERMIC_APP_TITLE "Termic relay race acceptance"
#define main termic_workspace_main
#include "../gui.c"
#undef main
static int failed;
#define CHECK(x) do{if(!(x)){failed=__LINE__;goto finish;}}while(0)
int main(int argc,char **argv)
{
    char path[PATH_SIZE],report[128];int i,overlap=0;ULONG signals,id;
    if(argc!=2 || strlen(argv[1])>180 || !strstr(argv[1],"/Acceptance/"))return 20;
    strcpy(project_root,argv[1]);join(project,project_root,"Demo");strcpy(current,project);
    join(fixture_agent,project_root,"RaceWorker");join(fixture_queue,project_root,"queue.json");
    ((struct Process *)FindTask(NULL))->pr_WindowPtr=(APTR)-1;
    MUIMasterBase=OpenLibrary("muimaster.library",21);
    IntuitionBase=(struct IntuitionBase *)OpenLibrary("intuition.library",37);
    GfxBase=(struct GfxBase *)OpenLibrary("graphics.library",37);DiskfontBase=OpenLibrary("diskfont.library",37);
    CHECK(MUIMasterBase && IntuitionBase && GfxBase && DiskfontBase);
    monitor_fixture=1;
    if(!build_ui()) {printf("UI creation failed: class=%p app=%p win=%p profiles=%p access=%p\n",workspace_class,app,win,profile_window,access_window);fflush(stdout);CHECK(0);}
    {struct FileInfoBlock info;struct DateStamp now;BPTR lock;char *raw;
     raw=read_text(TERMIC_RELAY_ROOT "/host.json",256);printf("CAPACITY JSON %s\n",raw?raw:"MISSING");free(raw);
     lock=Lock((STRPTR)TERMIC_RELAY_ROOT "/host.json",ACCESS_READ);DateStamp(&now);
     if(lock){if(Examine(lock,&info))printf("CAPACITY dates %ld %ld %ld / %ld %ld %ld\n",now.ds_Days,now.ds_Minute,now.ds_Tick,info.fib_Date.ds_Days,info.fib_Date.ds_Minute,info.fib_Date.ds_Tick);UnLock(lock);}
     fflush(stdout);}
    for(i=0;i<600 && relay_capacity()!=2;i++)Delay(1);
    CHECK(relay_capacity()==2);memset(&task_flow,0,sizeof(task_flow));task_flow.parallel=2;flow_valid=1;
    for(i=0;i<2;i++) {
        join(path,project,i?"Tasks/second":"Tasks/first");CHECK(flow_add(&task_flow,path,0));
        task_flow.items[i].race=1;
    }
    CHECK(flow_persist());
    for(i=0;i<600 && (task_flow.items[0].state!=FLOW_RUNNING || task_flow.items[1].state!=FLOW_RUNNING);i++){flow_tick();Delay(1);}
    CHECK(task_flow.items[0].state==FLOW_RUNNING && task_flow.items[1].state==FLOW_RUNNING);
    for(i=0;i<1200;i++) {
        if(worker_registered(task_flow.items[0].path) && worker_registered(task_flow.items[1].path)){overlap=1;break;}
        Delay(1);
    }
    CHECK(overlap);join(path,project_root,"overlap.txt");CHECK(save_text(path,"BOTH_REGISTERED",32));
    for(i=0;i<2400 && any_jobs();i++) {
        while((id=DoMethod(app,MUIM_Application_NewInput,&signals))!=0){}
        poll_jobs();Delay(5);
    }
    CHECK(!any_jobs());CHECK(task_flow.items[0].state==FLOW_COMPLETE);
    CHECK(task_flow.items[1].state==FLOW_CANCELLED && task_flow.items[1].stop_requested);
    CHECK(!worker_registered(task_flow.items[0].path) && !worker_registered(task_flow.items[1].path));
finish:
    /* Cancel only fixture-owned workers on failure; never signal production UI. */
    for(i=0;i<16;i++)if(jobs[i].active)cancel_at(jobs[i].path);
    for(i=0;i<600 && any_jobs();i++){poll_jobs();Delay(5);}
    cli_view_cleanup();termic_monitor_close();if(app)MUI_DisposeObject(app);navigation_free_class();
    if(keyeditor_class)__termic_mui_unclass(MUIMasterBase,keyeditor_class);
    if(workspace_class)__termic_mui_unclass(MUIMasterBase,workspace_class);
    if(board_list_class)__termic_mui_unclass(MUIMasterBase,board_list_class);
    if(action_icon_class)__termic_mui_unclass(MUIMasterBase,action_icon_class);
    if(bodyfont)CloseFont(bodyfont);if(codefont)CloseFont(codefont);
    if(DiskfontBase)CloseLibrary(DiskfontBase);if(GfxBase)CloseLibrary((struct Library *)GfxBase);
    if(IntuitionBase)CloseLibrary((struct Library *)IntuitionBase);if(MUIMasterBase)CloseLibrary(MUIMasterBase);
    snprintf(report,sizeof(report),"%s line=%d overlap=%d",failed?"FAIL":"PASS",failed,overlap);
    join(path,argv[1],"race.result");save_text(path,report,128);return failed?20:0;
}
