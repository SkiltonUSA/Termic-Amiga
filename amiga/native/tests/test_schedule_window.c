/* Studio313, Dominic Skilton - 2026-12-08
 * - Exercise native feature behavior with isolated synthetic fixtures.
 * - Keep failures reproducible and production workspaces untouched.
 * Licence: AGPL-3.0-or-later; see LICENSE. */
/* Isolated MUI scheduling acceptance. Real native builds and offline messages. */
static char fixture_schedule_file[512],fixture_messages_file[512];
static unsigned long fixture_clock;
static unsigned long fixture_now(void){return fixture_clock;}
#define TERMIC_SCHEDULE_NOW fixture_now
#define SCHEDULE_PORT "Termic.Schedule.Test.1"
#define SCHEDULE_FILE fixture_schedule_file
#define MESSAGES_FILE fixture_messages_file
#define TERMIC_APP_BASE "TERMICSCHEDULECHECK"
#define TERMIC_APP_TITLE "Termic scheduling acceptance"
#define save_text fixture_save
#define profiles_load fixture_profiles
#define main termic_workspace_main
#include "../gui.c"
#undef main
#undef save_text
#undef profiles_load
int save_text(const char *,const char *,size_t);
int profiles_load(struct AgentProfiles *);
int fixture_save(const char *path,const char *text,size_t limit)
{
 char mapped[PATH_SIZE];
 if(!strcmp(path,"Termic:Config/last-workspace")){join(mapped,project_root,"last-workspace");return save_text(mapped,text,limit);}
 if(strncmp(path,project_root,strlen(project_root)) || path[strlen(project_root)]!='/')return 0;
 return save_text(path,text,limit);
}
int fixture_profiles(struct AgentProfiles *p)
{
 struct AgentProfiles *real=malloc(sizeof(*real));int i,j,ok=0;
 profiles_defaults(p);
 if(real && profiles_load(real) && (i=profile_find(real,"tiny"))>=0 && (j=profile_find(p,"tiny"))>=0){
  p->items[j]=real->items[i];strcpy(p->items[j].name,"Offline test agent");ok=1;
 }
 free(real);return ok;
}
static void phase(const char *text)
{char path[PATH_SIZE];join(path,project_root,"progress.txt");save_text(path,text,128);}
static int failed;
#define CHECK(x) do{if(!(x)){failed=__LINE__;goto finish;}}while(0)
static void pump(void)
{
 ULONG id,signals;
 while((id=DoMethod(app,MUIM_Application_NewInput,&signals))!=0){
  if(id>=SC_OPEN && id<=SC_TASK)schedule_event(id);else workspace_event(id);
 }
 schedule_handle_mail(0);workspace_layout();cli_view_poll();poll_jobs();Delay(2);
}
static int settled(int index)
{int i;for(i=0;i<1500;i++){pump();if(schedules.items[index].state!=SCHED_RUNNING)return schedules.items[index].state==SCHED_DONE;}return 0;}
static void date_field(unsigned long when)
{char date[24];schedule_format_time(when,date);set(schedule_when,MUIA_String_Contents,date);}
int main(int argc,char **argv)
{
 char path[512],*raw,*shown,report[128];int i;unsigned long claimed;struct Window *w;
 struct Schedules *saved=NULL;
 if(argc!=2 || !strstr(argv[1],"/Acceptance/") || strlen(argv[1])>140)return 20;
 strcpy(project_root,argv[1]);join(fixture_schedule_file,project_root,"schedules.json");join(fixture_messages_file,project_root,"messages.json");
 join(project,project_root,"Workspace");strcpy(current,project);mkdir_safe(project);
 ((struct Process *)FindTask(NULL))->pr_WindowPtr=(APTR)-1;
 MUIMasterBase=OpenLibrary("muimaster.library",21);IntuitionBase=(struct IntuitionBase *)OpenLibrary("intuition.library",37);
 GfxBase=(struct GfxBase *)OpenLibrary("graphics.library",37);DiskfontBase=OpenLibrary("diskfont.library",37);
 CHECK(MUIMasterBase && IntuitionBase && GfxBase && DiskfontBase);monitor_fixture=1;CHECK(build_ui());
 phase("Checking Termic path");CHECK(exists("Termic:TermicAgent") && exists("Termic:BuildProject"));
 phase("Loading offline profile");CHECK(fixture_profiles(&profile_live));
 phase("Parsing schedule time");CHECK(schedule_parse_time("2026-12-08 09:00",&fixture_clock));
 join(path,current,"main.c");CHECK(save_text(path,"int main(void) { return 0; }\n",128));
 join(path,current,"task.txt");CHECK(save_text(path,"Original instructions stay unchanged.\n",128));
 join(path,current,"agent-profile");CHECK(save_text(path,"tiny",32));
 phase("Opening schedule editor");CHECK(workspace_open_initial());set(source,MUIA_TextEditor_HasChanged,FALSE);set(prompt,MUIA_TextEditor_HasChanged,FALSE);
 task_flow.parallel=1;task_flow.paused=1;message_valid_queue=1;message_queue.next_id=1;message_queue.paused=1;
 /* Route message ID allocation to a fixture file too, never the user's queue. */
 schedule_startup();CHECK(schedule_valid_store && schedules.count==0);
 schedule_event(SC_OPEN);pump();CHECK(value(schedule_window,MUIA_Window_Open));
 CHECK(((struct KeyEditorData *)INST_DATA(keyeditor_class->mcc_Class,schedule_body))->dark);
 set(schedule_name,MUIA_String_Contents,"Nightly C build");set(schedule_action,MUIA_Cycle_Active,SCHED_BUILD);
 set(schedule_repeat,MUIA_Cycle_Active,SCHED_DAILY);date_field(fixture_clock+60);
 schedule_event(SC_SAVE);CHECK(schedules.count==1 && !schedules.items[0].enabled);
 CHECK(!any_jobs());schedule_event(SC_ENABLE);CHECK(schedules.items[0].enabled);
 phase("First scheduled build");fixture_clock=schedules.items[0].due;schedule_tick();CHECK(schedules.items[0].state==SCHED_RUNNING && any_jobs());
 schedule_report_path(schedules.items,path);raw=read_text(path,1024);CHECK(raw && strstr(raw,"Outcome: Pending"));free(raw);
 claimed=schedules.items[0].claimed;schedule_event(SC_SAVE);CHECK(schedules.items[0].claimed==claimed && schedules.items[0].state==SCHED_RUNNING);
 CHECK(settled(0));CHECK(schedules.items[0].result==0 && schedules.items[0].runs==1);
 schedule_tick();CHECK(schedules.items[0].runs==1);
 schedule_report_path(schedules.items,path);raw=read_text(path,1024);CHECK(raw && strstr(raw,"Finished"));free(raw);
 schedule_event(SC_REPORT);shown=(char *)DoMethod(output,MUIM_TextEditor_ExportText);CHECK(shown && strstr(shown,"Nightly C build"));FreeVec(shown);
 /* An edited source delays its schedule without destroying the buffer. */
 phase("Recurring build and pause");set(source,MUIA_TextEditor_HasChanged,TRUE);fixture_clock=schedules.items[0].due+3*86400UL;schedule_tick();CHECK(!any_jobs());
 set(source,MUIA_TextEditor_HasChanged,FALSE);fixture_clock+=5;schedule_tick();CHECK(any_jobs() && schedules.items[0].runs==2);
 schedule_event(SC_PAUSE);CHECK(!schedules.items[0].enabled && schedules.items[0].state==SCHED_RUNNING);
 CHECK(settled(0));CHECK(schedules.items[0].due>fixture_clock);
 /* A delayed message keeps the task and its saved instruction file. */
 phase("Delayed offline message");schedule_event(SC_NEW);set(schedule_name,MUIA_String_Contents,"Offline guide check");set(schedule_action,MUIA_Cycle_Active,SCHED_MESSAGE);
 for(i=0;i<schedule_profile_count;i++)if(!strcmp(schedule_profile_ids[i],"tiny"))break;
 CHECK(i<schedule_profile_count);set(schedule_profile,MUIA_Cycle_Active,i);set(schedule_body,MUIA_TextEditor_Contents,"/docs cli");
 date_field(fixture_clock+60);schedule_event(SC_SAVE);CHECK(schedules.count==2);schedule_event(SC_ENABLE);
 fixture_clock=schedules.items[1].due;schedule_tick();CHECK(schedules.items[1].state==SCHED_RUNNING);CHECK(settled(1));
 join(path,current,"task.txt");raw=read_text(path,128);CHECK(raw && !strcmp(raw,"Original instructions stay unchanged.\n"));free(raw);
 CHECK(schedules.items[1].message_id && !strcmp(schedules.items[1].last_path,current));
 /* Reopening an uncertain claim cannot dispatch it again. */
 phase("Interrupted-run recovery");saved=malloc(sizeof(*saved));CHECK(saved);*saved=schedules;
 schedules.items[0].state=SCHED_RUNNING;CHECK(schedules_save(&schedules,SCHEDULE_FILE));schedule_startup();
 CHECK(schedules.items[0].state==SCHED_ATTENTION && !schedules.items[0].enabled);CHECK(!any_jobs());
 schedules=*saved;free(saved);saved=NULL;CHECK(schedules_save(&schedules,SCHEDULE_FILE));
 /* Archiving a source task must not silently restart it. */
 schedules.items[0].enabled=1;fixture_clock=schedules.items[0].due;
 join(path,current,"state.txt");CHECK(save_text(path,"Archived",32));schedule_tick();
 CHECK(!any_jobs() && schedules.items[0].state==SCHED_ATTENTION && !schedules.items[0].enabled);
 CHECK(save_text(path,"Ready",32));schedules.items[0].state=SCHED_DONE;
 phase("Timer and window scaling");
 /* The scheduler's idle timer yields immediately to interactive work. */
 timer_port=CreateMsgPort();CHECK(timer_port);timer_io=(struct timerequest *)CreateIORequest(timer_port,sizeof(*timer_io));CHECK(timer_io);
 CHECK(!OpenDevice(TIMERNAME,UNIT_VBLANK,(struct IORequest *)timer_io,0));timer_open=1;
 schedules.items[0].enabled=1;schedules.items[0].due=fixture_clock+3600;arm_timer();CHECK(timer_slice==30000000UL);
 colour_pending=1;arm_timer();CHECK(timer_slice==500000UL);colour_pending=0;schedules.items[0].enabled=0;
 if(timer_pending){AbortIO((struct IORequest *)timer_io);WaitIO((struct IORequest *)timer_io);timer_pending=0;}
 set(schedule_list,MUIA_List_Active,1);schedule_event(SC_SELECT);pump();
 w=(struct Window *)value(schedule_window,MUIA_Window_Window);CHECK(w);ChangeWindowBox(w,0,30,640,480);
 for(i=0;i<5;i++)pump();
 snprintf(report,sizeof(report),"editor height=%lu top=%lu bottom=%lu note=%lu list=%lu",value(schedule_body,MUIA_Height),
  value(schedule_body,MUIA_TopEdge),value(schedule_body,MUIA_BottomEdge),value(schedule_note,MUIA_TopEdge),value(schedule_choices,MUIA_Height));
 join(path,project_root,"geometry.txt");CHECK(save_text(path,report,127));
 join(path,project_root,"projects-drawer");CHECK(save_text(path,project_root,383));
 join(path,project_root,"mcp-enabled");CHECK(save_text(path,"1",1));
 schedule_listen();CHECK(schedule_port);
 join(path,project_root,"window.ready");CHECK(save_text(path,"READY",32));
 for(i=0;i<6000;i++){pump();join(path,project_root,"window.close");if(exists(path))break;}CHECK(i<6000);
 CHECK(schedules_load(&schedules,SCHEDULE_FILE));
 CHECK(value(schedule_body,MUIA_Height)>=48);
 CHECK(value(schedule_body,MUIA_BottomEdge)<value(schedule_note,MUIA_TopEdge));
 ChangeWindowBox(w,0,30,340,280);for(i=0;i<5;i++)pump();
 snprintf(report,sizeof(report),"compact %lu x %lu min %lu x %lu",(ULONG)w->Width,(ULONG)w->Height,(ULONG)w->MinWidth,(ULONG)w->MinHeight);
 join(path,project_root,"geometry-small.txt");CHECK(save_text(path,report,127));CHECK(w->Width==340 && w->Height==280);
 schedule_event(SC_CLOSE);CHECK(!value(schedule_window,MUIA_Window_Open));
finish:
 schedule_disconnect();free(saved);
 /* If a build failed, let its owned worker finish before disposing the GUI. */
 for(i=0;app && any_jobs() && i<1500;i++)pump();
 if(any_jobs() && !failed)failed=__LINE__;
 snprintf(report,sizeof(report),"%s line=%d closed=%d\n",failed?"FAIL":"PASS",failed,!any_jobs());
 join(path,project_root,"window.result");save_text(path,report,128);
 while(app && any_jobs())pump();
 if(timer_pending){AbortIO((struct IORequest *)timer_io);WaitIO((struct IORequest *)timer_io);}
 if(timer_open)CloseDevice((struct IORequest *)timer_io);if(timer_io)DeleteIORequest((struct IORequest *)timer_io);if(timer_port)DeleteMsgPort(timer_port);
 cli_view_cleanup();termic_monitor_close();view_cache_cleanup();
 if(app)MUI_DisposeObject(app);navigation_free_class();
 dispose_input_classes();
 if(workspace_class)__termic_mui_unclass(MUIMasterBase,workspace_class);
 if(board_list_class)__termic_mui_unclass(MUIMasterBase,board_list_class);
 if(action_icon_class)__termic_mui_unclass(MUIMasterBase,action_icon_class);
 if(bodyfont)CloseFont(bodyfont);if(codefont)CloseFont(codefont);
 if(DiskfontBase)CloseLibrary(DiskfontBase);if(GfxBase)CloseLibrary((struct Library *)GfxBase);
 if(IntuitionBase)CloseLibrary((struct Library *)IntuitionBase);if(MUIMasterBase)CloseLibrary(MUIMasterBase);
 return failed?20:0;
}
