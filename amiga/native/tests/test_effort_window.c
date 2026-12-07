/* MUI profile effort controls, isolated preference files, no cloud requests. */
#define TERMIC_APP_BASE "TERMICEFFORTCHECK"
#define TERMIC_APP_TITLE "Termic effort acceptance"
#define profiles_load fixture_profiles
#define read_text fixture_read
#define save_text fixture_save
#define main termic_workspace_main
#include "../gui.c"
#undef main
#undef profiles_load
#undef read_text
#undef save_text
char *read_text(const char *,size_t);
int save_text(const char *,const char *,size_t);
static int prefpath(const char *path,char *out)
{
 if(!strcmp(path,"Termic:Config/agents.json")){join(out,project_root,"saved.json");return 1;}
 if(!strcmp(path,"ENV:Termic/agents.json")){join(out,project_root,"used.json");return 1;}
 return 0;
}
char *fixture_read(const char *path,size_t limit)
{
 char mapped[PATH_SIZE];
 if(prefpath(path,mapped))return read_text(mapped,limit);
 if(strncmp(path,project_root,strlen(project_root)) || path[strlen(project_root)]!='/')return NULL;
 return read_text(path,limit);
}
int fixture_save(const char *path,const char *text,size_t limit)
{
 char mapped[PATH_SIZE];
 if(prefpath(path,mapped))return save_text(mapped,text,limit);
 if(strncmp(path,project_root,strlen(project_root)) || path[strlen(project_root)]!='/')return 0;
 return save_text(path,text,limit);
}
int fixture_profiles(struct AgentProfiles *p)
{
 char path[PATH_SIZE],*raw;int ok;
 join(path,project_root,"used.json");raw=read_text(path,PROFILE_LIMIT);
 if(!raw){join(path,project_root,"saved.json");raw=read_text(path,PROFILE_LIMIT);}
 if(raw){ok=profiles_parse(p,raw);free(raw);return ok;}
 profiles_defaults(p);profile_add(p,5,-1);profile_add(p,6,-1);profile_add(p,7,-1);return 1;
}
static int failed;
#define CHECK(x) do{if(!(x)){failed=__LINE__;goto finish;}}while(0)
static void pump(void)
{
 ULONG id,signals;int i;
 for(i=0;i<4;i++){
  while((id=DoMethod(app,MUIM_Application_NewInput,&signals))!=0)if(id>=PF_OPEN && id<=PF_ADDTINY)profile_event(id);
  workspace_layout();Delay(2);
 }
}
static void select_profile(int index)
{
 pump();set(profile_list,MUIA_List_Active,index);pump();
}
int main(int argc,char **argv)
{
 char path[512],report[128],*raw;int i;struct Window *window;struct AgentProfiles check;
 if(argc!=2 || !strstr(argv[1],"/Acceptance/") || strlen(argv[1])>300)return 20;
 strcpy(project_root,argv[1]);((struct Process *)FindTask(NULL))->pr_WindowPtr=(APTR)-1;
 MUIMasterBase=OpenLibrary("muimaster.library",21);IntuitionBase=(struct IntuitionBase *)OpenLibrary("intuition.library",37);
 GfxBase=(struct GfxBase *)OpenLibrary("graphics.library",37);DiskfontBase=OpenLibrary("diskfont.library",37);
 CHECK(MUIMasterBase && IntuitionBase && GfxBase && DiskfontBase);monitor_fixture=1;CHECK(build_ui());
 profile_event(PF_OPEN);select_profile(3);pump();
 CHECK(!value(profile_effort_picker,MUIA_Disabled));CHECK(value(profile_effort_picker,MUIA_Cycle_Active)==0);
 set(profile_effort_picker,MUIA_Cycle_Active,6);profile_event(PF_SAVE);pump();
 join(path,project_root,"saved.json");raw=read_text(path,PROFILE_LIMIT);CHECK(raw && profiles_parse(&check,raw));free(raw);CHECK(check.items[3].effort==6);
 profile_event(PF_OPEN);select_profile(3);set(profile_effort_picker,MUIA_Cycle_Active,1);profile_event(PF_CANCEL);pump();
 profile_event(PF_OPEN);select_profile(3);CHECK(value(profile_effort_picker,MUIA_Cycle_Active)==6);
 set(profile_effort_picker,MUIA_Cycle_Active,2);profile_event(PF_USE);pump();
 CHECK(fixture_profiles(&check) && check.items[3].effort==2);
 join(path,project_root,"saved.json");raw=read_text(path,PROFILE_LIMIT);CHECK(raw && profiles_parse(&check,raw));free(raw);CHECK(check.items[3].effort==6);
 join(path,project_root,"used.json");CHECK(DeleteFile(path));CHECK(fixture_profiles(&check) && check.items[3].effort==6);
 profile_event(PF_OPEN);select_profile(4);CHECK(!value(profile_effort_picker,MUIA_Disabled));
 CHECK(profile_effort_picker==profile_effort_claude && value(profile_effort_group,MUIA_Group_ActivePage)==1);
 CHECK(claude_efforts[6]==NULL);
 set(profile_effort_picker,MUIA_Cycle_Active,5);profile_store_fields();CHECK(profile_draft.items[4].effort==5);
 select_profile(5);CHECK(value(profile_effort_picker,MUIA_Disabled));select_profile(2);CHECK(value(profile_effort_picker,MUIA_Disabled));
 select_profile(3);set(profile_window,MUIA_Window_Title,"Termic: Effort test");pump();
 window=(struct Window *)value(profile_window,MUIA_Window_Window);CHECK(window);
 ChangeWindowBox(window,10,20,640,480);pump();CHECK(window->Width<=1000 && window->Height<=650);
 CHECK(value(profile_effort_picker,MUIA_Cycle_Active)==6);
 ChangeWindowBox(window,20,30,1000,600);pump();
 join(path,project_root,"window.ready");CHECK(save_text(path,"READY",32));
 for(i=0;i<6000;i++){pump();join(path,project_root,"window.close");if(exists(path))break;}CHECK(i<6000);
finish:
 if(profile_window)profile_event(PF_CANCEL);
 cli_view_cleanup();termic_monitor_close();if(app)MUI_DisposeObject(app);navigation_free_class();
 if(keyeditor_class)__termic_mui_unclass(MUIMasterBase,keyeditor_class);
 if(workspace_class)__termic_mui_unclass(MUIMasterBase,workspace_class);
 if(board_list_class)__termic_mui_unclass(MUIMasterBase,board_list_class);
 if(action_icon_class)__termic_mui_unclass(MUIMasterBase,action_icon_class);
 if(bodyfont)CloseFont(bodyfont);if(codefont)CloseFont(codefont);
 if(DiskfontBase)CloseLibrary(DiskfontBase);if(GfxBase)CloseLibrary((struct Library *)GfxBase);
 if(IntuitionBase)CloseLibrary((struct Library *)IntuitionBase);if(MUIMasterBase)CloseLibrary(MUIMasterBase);
 snprintf(report,sizeof(report),"%s line=%d closed=1",failed?"FAIL":"PASS",failed);
 join(path,argv[1],"window.result");save_text(path,report,128);
 return failed?20:0;
}
