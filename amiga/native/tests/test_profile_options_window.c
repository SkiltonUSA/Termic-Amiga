/* MUI profile effort controls, isolated preference files, no cloud requests. */
#define TERMIC_APP_BASE "TERMICOPTIONSCHECK"
#define TERMIC_APP_TITLE "Termic profile options acceptance"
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
 if(!strcmp(path,"ENV:Termic/prompts.json")){join(out,project_root,"prompts-used.json");return 1;}
 if(!strcmp(path,"Termic:Config/prompts.json")){join(out,project_root,"prompts-saved.json");return 1;}
 return 0;
}
char *fixture_read(const char *path,size_t limit)
{
 char mapped[PATH_SIZE];
 if(!strcmp(path,"Termic:Prompts/defaults.json")) {
  const char *text="[{\"id\":\"builtin:fixture\",\"title\":\"Review fixture\",\"body\":\"Explain the test results.\"}]";
  char *copy=malloc(strlen(text)+1);if(copy)strcpy(copy,text);return copy;
 }
 if(!strcmp(path,"ENV:Termic/prompts.json") || !strcmp(path,"Termic:Config/prompts.json")) {
  char *copy=malloc(3);if(copy)strcpy(copy,"{}");return copy;
 }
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
  while((id=DoMethod(app,MUIM_Application_NewInput,&signals))!=0){if(id>=PF_OPEN && id<=PF_PRESET)profile_event(id);else if(id>=PL_OPEN && id<=PL_INSERT)prompts_event(id);else if(id>=IM_OPEN && id<=IM_CLOSE)images_event(id);}
  workspace_layout();Delay(2);
 }
}
static void select_profile(int index)
{
 pump();set(profile_list,MUIA_List_Active,index);pump();
}
static int image_checks(void)
{
    char source[PATH_SIZE],path[PATH_SIZE];cJSON *items;int ok;
    strcpy(current,project_root);images_event(IM_OPEN);pump();
    if(!value(images_window,MUIA_Window_Open))return 0;
    join(source,project_root,"fixture.png");items=attachments_load(project_root);
    if(!items)return 0;
    ok=images_add_path(items,source) && images_add_path(items,source) && !images_add_path(items,source);
    cJSON_Delete(items);if(!ok)return 0;images_refresh();
    if(value(images_list,MUIA_List_Entries)!=2)return 0;
    set(images_list,MUIA_List_Active,0);images_event(IM_REMOVE);pump();
    if(value(images_list,MUIA_List_Entries)!=1 || !exists(source))return 0;
    join(path,project_root,".busy");if(!save_text(path,"fixture",32))return 0;
    images_event(IM_REMOVE);pump();ok=value(images_list,MUIA_List_Entries)==1;DeleteFile(path);
    if(!ok)return 0;
    set(images_list,MUIA_List_Active,0);images_event(IM_REMOVE);pump();
    if(value(images_list,MUIA_List_Entries)!=0)return 0;
    items=attachments_load(project_root);if(!items)return 0;ok=images_add_path(items,source);cJSON_Delete(items);
    images_refresh();return ok;
}
int main(int argc,char **argv)
{
 char path[512],report[128],*raw;int i;struct Window *window;struct AgentProfiles check;
 if(argc!=2 || !strstr(argv[1],"/Acceptance/") || strlen(argv[1])>300)return 20;
 strcpy(project_root,argv[1]);((struct Process *)FindTask(NULL))->pr_WindowPtr=(APTR)-1;
 MUIMasterBase=OpenLibrary("muimaster.library",21);IntuitionBase=(struct IntuitionBase *)OpenLibrary("intuition.library",37);
 GfxBase=(struct GfxBase *)OpenLibrary("graphics.library",37);DiskfontBase=OpenLibrary("diskfont.library",37);
 CHECK(MUIMasterBase && IntuitionBase && GfxBase && DiskfontBase);monitor_fixture=1;CHECK(build_ui());
 CHECK(((struct KeyEditorData *)INST_DATA(keyeditor_class->mcc_Class,profile_instructions_editor))->dark);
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
 select_profile(3);
 set(profile_preset_picker,MUIA_Cycle_Active,0);profile_event(PF_PRESET);
 CHECK(profile_draft.items[3].readonly && profile_draft.items[3].effort==1);
 set(profile_instructions_editor,MUIA_TextEditor_Contents,"Use C89 and report tests.");
 profile_event(PF_SAVE);pump();CHECK(fixture_profiles(&check) && check.items[3].readonly && strstr(check.items[3].instructions,"Use C89"));
 profile_event(PF_OPEN);select_profile(3);set(profile_preset_picker,MUIA_Cycle_Active,2);profile_event(PF_PRESET);
 CHECK(profile_draft.items[3].steps==32 && !profile_draft.items[3].readonly);
 set(profile_instructions_editor,MUIA_TextEditor_Contents,"Discard this.");profile_event(PF_CANCEL);pump();
 CHECK(fixture_profiles(&check) && check.items[3].readonly && !strstr(check.items[3].instructions,"Discard"));
 profile_event(PF_OPEN);select_profile(3);set(profile_preset_picker,MUIA_Cycle_Active,1);profile_event(PF_PRESET);profile_event(PF_USE);pump();
 CHECK(fixture_profiles(&check) && check.items[3].steps==16 && check.items[3].effort==2);
 join(path,project_root,"saved.json");raw=read_text(path,PROFILE_LIMIT);CHECK(raw && profiles_parse(&check,raw));free(raw);CHECK(check.items[3].readonly);
 strcpy(current,project_root);prompt_loaded=1;set(profile_picker,MUIA_Cycle_Active,3);
 set(prompt,MUIA_TextEditor_Contents,"Existing task.");prompts_event(PL_OPEN);pump();
 CHECK(value(prompts_window,MUIA_Window_Open));CHECK(!strcmp(prompts_profile_id,profile_live.items[3].id));
 set(prompts_destination,MUIA_Cycle_Active,1);prompts_event(PL_INSERT);pump();
 CHECK(value(profile_window,MUIA_Window_Open) && !value(prompts_window,MUIA_Window_Open));
 profile_store_fields();CHECK(strstr(profile_draft.items[3].instructions,"Explain the test results."));
 raw=(char *)DoMethod(prompt,MUIM_TextEditor_ExportText);CHECK(raw && strstr(raw,"Existing task.") && !strstr(raw,"Explain"));FreeVec(raw);
 profile_event(PF_CANCEL);pump();CHECK(fixture_profiles(&check) && !strstr(check.items[3].instructions,"Explain"));
 prompts_event(PL_OPEN);pump();prompts_event(PL_INSERT);pump();
 raw=(char *)DoMethod(prompt,MUIM_TextEditor_ExportText);CHECK(raw && strstr(raw,"Existing task.") && strstr(raw,"Explain"));FreeVec(raw);
 profile_event(PF_OPEN);select_profile(3);
 CHECK(!value(profile_fork,MUIA_Disabled) && !value(profile_advice,MUIA_Disabled));
 set(profile_fork,MUIA_Cycle_Active,1);set(profile_advice,MUIA_Cycle_Active,1);
 set(profile_before_hook,MUIA_String_Contents,"before.rexx");set(profile_after_hook,MUIA_String_Contents,"after.py");
 profile_event(PF_USE);pump();CHECK(fixture_profiles(&check) && check.items[3].fork && check.items[3].advice);
 CHECK(!strcmp(check.items[3].before_hook,"before.rexx") && !strcmp(check.items[3].after_hook,"after.py"));
 profile_event(PF_OPEN);select_profile(3);set(profile_role,MUIA_Cycle_Active,1);profile_store_fields();profile_show(3);
 CHECK(value(profile_before_hook,MUIA_Disabled) && value(profile_after_hook,MUIA_Disabled));
 select_profile(5);CHECK(value(profile_fork,MUIA_Disabled) && value(profile_advice,MUIA_Disabled));
 profile_event(PF_CANCEL);pump();
 profile_event(PF_OPEN);select_profile(3);set(profile_window,MUIA_Window_Title,"Termic: Profile options test");set(profile_tabs,MUIA_Group_ActivePage,1);pump();
 window=(struct Window *)value(profile_window,MUIA_Window_Window);CHECK(window);
 ChangeWindowBox(window,10,20,640,480);pump();CHECK(window->Width<=1000 && window->Height<=650);
 CHECK(value(profile_effort_picker,MUIA_Cycle_Active)==2);
 ChangeWindowBox(window,20,30,1000,600);pump();
 join(path,project_root,"window.ready");CHECK(save_text(path,"READY",32));
 for(i=0;i<6000;i++){pump();join(path,project_root,"window.close");if(exists(path))break;}CHECK(i<6000);
 profile_event(PF_CANCEL);pump();CHECK(image_checks());
 window=(struct Window *)value(images_window,MUIA_Window_Window);CHECK(window);
 ChangeWindowBox(window,20,30,340,280);pump();CHECK(window->Width<=340 && window->Height<=280);
 ChangeWindowBox(window,20,30,640,300);pump();
 join(path,project_root,"images.ready");CHECK(save_text(path,"READY",32));
 for(i=0;i<6000;i++){pump();join(path,project_root,"images.close");if(exists(path))break;}CHECK(i<6000);
 images_event(IM_CLOSE);pump();CHECK(!value(images_window,MUIA_Window_Open));
finish:
 if(images_window)images_event(IM_CLOSE);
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
