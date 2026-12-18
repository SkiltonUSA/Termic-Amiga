/* Studio313, Dominic Skilton - 2026-12-08
 * - Exercise native feature behavior with isolated synthetic fixtures.
 * - Keep failures reproducible and production workspaces untouched.
 * Licence: AGPL-3.0-or-later; see LICENSE. */
/* Synthetic Git form acceptance. Capture requests; never touch a real repository. */
static int fixture_submit(const char *);
#define TERMIC_GIT_REVIEW_SUBMIT fixture_submit
#define TERMIC_APP_BASE "TERMICGITREVIEWCHECK"
#define TERMIC_APP_TITLE "Termic Git review acceptance"
#define main termic_workspace_main
#include "../gui.c"
#undef main
static char *submitted;
static int fixture_submit(const char *wire)
{free(submitted);submitted=malloc(strlen(wire)+1);if(!submitted)return 0;strcpy(submitted,wire);return 1;}
static int failed;
#define CHECK(x) do{if(!(x)){failed=__LINE__;goto finish;}}while(0)
static void pump(void)
{ULONG id,sigs;int i;for(i=0;i<4;i++){while((id=DoMethod(app,MUIM_Application_NewInput,&sigs))!=0){workspace_event(id);if(id>=GR_OPEN && id<=GR_CLOSE)git_review_event(id);}workspace_layout();Delay(2);}}
int main(int argc,char **argv)
{
 char path[PATH_SIZE],result[128];int i;struct Window *w;cJSON *request=NULL;
 if(argc!=2 || !strstr(argv[1],"/Acceptance/") || strlen(argv[1])>140)return 20;
 ((struct Process *)FindTask(NULL))->pr_WindowPtr=(APTR)-1;
 strcpy(project_root,argv[1]);strcpy(project,argv[1]);strcpy(current,argv[1]);strcpy(git_root,argv[1]);
 MUIMasterBase=OpenLibrary("muimaster.library",21);IntuitionBase=(struct IntuitionBase *)OpenLibrary("intuition.library",37);
 GfxBase=(struct GfxBase *)OpenLibrary("graphics.library",37);DiskfontBase=OpenLibrary("diskfont.library",37);
 CHECK(MUIMasterBase && IntuitionBase && GfxBase && DiskfontBase);monitor_fixture=1;CHECK(build_ui());
 profiles_defaults(&profile_live);CHECK(workspace_open_initial());
 set(source,MUIA_TextEditor_HasChanged,FALSE);set(prompt,MUIA_TextEditor_HasChanged,FALSE);
 join(path,current,".host-git.json");CHECK(save_text(path,"{\"action\":\"status\",\"repository\":\"example/fixture\",\"branch\":\"termic/test\",\"base\":\"main\",\"title\":\"\",\"body\":\"\"}",8192));
 set(schedule_window,MUIA_Window_Open,TRUE);pump();
 w=(struct Window *)value(schedule_window,MUIA_Window_Window);CHECK(w);
 ChangeWindowBox(w,0,30,640,480);pump();
 snprintf(result,sizeof(result),"schedule large %d x %d max %d x %d",w->Width,w->Height,w->MaxWidth,w->MaxHeight);
 join(path,project_root,"geometry.txt");save_text(path,result,128);CHECK(w->Width==640 && w->Height==480);
 ChangeWindowBox(w,0,30,340,280);pump();CHECK(w->Width==340 && w->Height==280);set(schedule_window,MUIA_Window_Open,FALSE);
 join(path,current,".host-git-review");
 CHECK(save_text(path,"{\"repository\":\"example/fixture\",\"branch\":\"termic/test\",\"rows\":[{\"kind\":\"issue\",\"label\":\"#42  Test the editor\",\"number\":42},{\"kind\":\"stage\",\"label\":\"Stage  main.c\",\"path\":\"main.c\",\"patch\":\"diff --git a/main.c b/main.c\\n--- a/main.c\\n+++ b/main.c\\n@@ -1 +1 @@\\n-old\\n+reviewed\\n\"}]}",4096));
 git_review_event(GR_OPEN);pump();CHECK(value(git_review_window,MUIA_Window_Open));
 CHECK(value(git_results,MUIA_List_Entries)==2);
 set(git_results,MUIA_List_Active,0);git_review_event(GR_PICK);pump();
 CHECK(value(git_review_operation,MUIA_Cycle_Active)==14);
 CHECK(value(gr_number,MUIA_ShowMe) && !value(gr_patch,MUIA_ShowMe) && !value(gr_draft,MUIA_Disabled));
 CHECK(!strcmp((char *)value(git_review_number,MUIA_String_Contents),"42"));
 git_review_event(GR_TASK);pump();
 CHECK(workspace_form_window && value(workspace_form_window,MUIA_Window_Open));
 CHECK(!strcmp((char *)value(workspace_form_title,MUIA_String_Contents),"Issue 42"));
 CHECK(!submitted);workspace_form_close();git_review_event(GR_OPEN);pump();
 set(git_results,MUIA_List_Active,1);git_review_event(GR_PICK);pump();
 CHECK(value(git_review_operation,MUIA_Cycle_Active)==4 && !submitted);
 CHECK(!value(gr_number,MUIA_ShowMe) && value(gr_patch,MUIA_ShowMe) && value(gr_draft,MUIA_Disabled));
 CHECK(!strcmp((char *)value(git_review_path,MUIA_String_Contents),"main.c"));
 CHECK(((struct KeyEditorData *)INST_DATA(keyeditor_class->mcc_Class,git_review_patch))->dark);
 set(git_review_operation,MUIA_Cycle_Active,2);set(git_review_path,MUIA_String_Contents,"main.c");
 git_review_event(GR_RUN);CHECK(submitted && !value(git_review_window,MUIA_Window_Open));
 request=cJSON_Parse(submitted);CHECK(request);
 CHECK(!strcmp(cJSON_GetStringValue(cJSON_GetObjectItem(request,"action")),"stage"));
 CHECK(!strcmp(cJSON_GetStringValue(cJSON_GetObjectItem(request,"path")),"main.c"));cJSON_Delete(request);request=NULL;
 free(submitted);submitted=NULL;git_review_event(GR_OPEN);
 set(git_review_operation,MUIA_Cycle_Active,15);set(git_review_number,MUIA_String_Contents,"not a number");
 git_review_event(GR_RUN);CHECK(!submitted && value(git_review_window,MUIA_Window_Open));
 set(git_review_number,MUIA_String_Contents,"42");git_review_event(GR_RUN);CHECK(submitted);
 request=cJSON_Parse(submitted);CHECK(request);CHECK(cJSON_GetObjectItem(request,"number")->valueint==42);
 CHECK(!strcmp(cJSON_GetStringValue(cJSON_GetObjectItem(request,"action")),"pull-review"));cJSON_Delete(request);request=NULL;
 git_review_event(GR_OPEN);set(git_results,MUIA_List_Active,1);git_review_event(GR_PICK);
 set(git_review_patch,MUIA_TextEditor_Contents,"diff --git a/main.c b/main.c\n--- a/main.c\n+++ b/main.c\n@@ -1 +1 @@\n-old\n+reviewed\n");
 pump();w=(struct Window *)value(git_review_window,MUIA_Window_Window);CHECK(w);ChangeWindowBox(w,0,30,640,480);pump();
 join(path,project_root,"window.ready");CHECK(save_text(path,"READY",32));
 for(i=0;i<6000;i++){pump();join(path,project_root,"window.close");if(exists(path))break;}CHECK(i<6000);
 ChangeWindowBox(w,0,30,340,280);pump();CHECK(w->Width==340 && w->Height==280);
 git_review_event(GR_CLOSE);CHECK(!value(git_review_window,MUIA_Window_Open));
finish:
 free(submitted);cJSON_Delete(request);cli_view_cleanup();termic_monitor_close();view_cache_cleanup();
 if(app)MUI_DisposeObject(app);navigation_free_class();
 dispose_input_classes();
 if(workspace_class)__termic_mui_unclass(MUIMasterBase,workspace_class);
 if(board_list_class)__termic_mui_unclass(MUIMasterBase,board_list_class);
 if(action_icon_class)__termic_mui_unclass(MUIMasterBase,action_icon_class);
 if(bodyfont)CloseFont(bodyfont);if(codefont)CloseFont(codefont);
 if(DiskfontBase)CloseLibrary(DiskfontBase);if(GfxBase)CloseLibrary((struct Library *)GfxBase);
 if(IntuitionBase)CloseLibrary((struct Library *)IntuitionBase);if(MUIMasterBase)CloseLibrary(MUIMasterBase);
 snprintf(result,sizeof(result),"%s line=%d closed=1\n",failed?"FAIL":"PASS",failed);
 join(path,project_root,"window.result");save_text(path,result,128);return failed?20:0;
}
