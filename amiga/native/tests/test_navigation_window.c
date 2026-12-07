/* Isolated hierarchy acceptance. No user preferences, workers or cloud calls. */
#define TERMIC_APP_BASE "TERMICNAVCHECK"
#define TERMIC_APP_TITLE "Termic navigation acceptance"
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
static int fail_save,failed;
static char alpha[PATH_SIZE],beta[PATH_SIZE],atask[PATH_SIZE],btask[PATH_SIZE];
static int owned(const char *path)
{return !strncmp(path,project_root,strlen(project_root)) && path[strlen(project_root)]=='/';}
char *fixture_read(const char *path,size_t limit)
{return owned(path)?read_text(path,limit):NULL;}
int fixture_save(const char *path,const char *text,size_t limit)
{return owned(path) && !fail_save?save_text(path,text,limit):0;}
int fixture_profiles(struct AgentProfiles *p){profiles_defaults(p);return 1;}
#define CHECK(x) do{if(!(x)){failed=__LINE__;goto finish;}}while(0)
static void pump(void)
{
 ULONG id,signals;int i;
 for(i=0;i<3;i++) {
  while((id=DoMethod(app,MUIM_Application_NewInput,&signals))!=0) {
   if(id==NAV_SELECT || id==NAV_TOGGLE || (id>=NAV_FILTER && id<=NAV_DELETE_CANCEL))navigation_event(id);
   else if(id>=WF_OPEN && id<=WF_CLOSE)workspace_form_event(id);
   else workspace_event(id);
  }
  workspace_layout();Delay(2);
 }
}
static void resize_window(struct Window *window,int width,int height)
{
 char path[PATH_SIZE],report[128];
 ChangeWindowBox(window,10,20,width,height);pump();
 snprintf(report,sizeof(report),"requested=%dx%d first=%dx%d",width,height,window->Width,window->Height);
 join(path,project_root,"resize-first.txt");save_text(path,report,128);
 /* MUI recalculates compact minima after the first Intuition size event. */
 if(window->Width!=width || window->Height!=height){ChangeWindowBox(window,10,20,width,height);pump();}
 snprintf(report,sizeof(report),"requested=%dx%d final=%dx%d list=%ld",width,height,window->Width,window->Height,(long)_mheight(navigation));
 join(path,project_root,"resize-final.txt");save_text(path,report,128);
}
static int row_index(const char *path,int kind)
{
 struct NavigationRow *row;int i=0;
 for(row=navigation_rows;row;row=row->next,i++)if(row->kind==kind && !strcmp(row->path,path))return i;
 return -1;
}
static int row_contains(const char *path,int kind,const char *text)
{
 char *line=NULL;int i=row_index(path,kind);
 if(i<0)return 0;DoMethod(navigation,MUIM_List_GetEntry,i,&line);
 return line && strstr(line,text)!=NULL;
}
static int select_path(const char *path,int kind)
{
 int i=row_index(path,kind);if(i<0)return 0;
 set(navigation,MUIA_List_Active,i);pump();return !strcmp(current,path);
}
static int source_contains(const char *text)
{
 char *raw=(char *)DoMethod(source,MUIM_TextEditor_ExportText);int found=raw && strstr(raw,text)!=NULL;
 if(raw)FreeVec(raw);return found;
}
static int disclosure_y(const char *path)
{
 struct MUI_List_TestPos_Result hit;int i=row_index(path,0),y;
 if(i<0)return -1;
 set(navigation,MUIA_List_First,0);pump();
 for(y=_mtop(navigation);y<=_mbottom(navigation);y++) {
  memset(&hit,0,sizeof(hit));hit.entry=-1;
  DoMethod(navigation,MUIM_List_TestPos,_mleft(navigation)+5,y,&hit);
  if(hit.entry==i)return y;
 }
 return -1;
}
static int disclosure(const char *path)
{
 struct IntuiMessage im;int y=disclosure_y(path);
 if(y<0)return 0;
 memset(&im,0,sizeof(im));im.Class=IDCMP_MOUSEBUTTONS;im.Code=SELECTDOWN;
 im.MouseX=_mleft(navigation)+5;im.MouseY=y;
 if(!navigation_pointer(&im))return 0;pump();return 1;
}
static int keyboard(int code)
{
 struct IntuiMessage im;set(win,MUIA_Window_ActiveObject,navigation_view);
 memset(&im,0,sizeof(im));im.Class=IDCMP_RAWKEY;im.Code=code;
 if(!navigation_pointer(&im))return 0;pump();return 1;
}
static int seed(const char *path,const char *name,const char *text)
{
 char file[PATH_SIZE];if(!mkdir_safe(path))return 0;
 join(file,path,"name.txt");if(!save_text(file,name,120))return 0;
 join(file,path,"main.c");return save_text(file,text,SOURCE_LIMIT);
}
static int frame(const char *name)
{
 char path[PATH_SIZE],control[64];int i;
 join(path,project_root,"window.ready");if(!save_text(path,name,64))return 0;
 snprintf(control,sizeof(control),"%s.next",name);join(path,project_root,control);
 for(i=0;i<6000;i++){pump();if(exists(path))return 1;}return 0;
}
int main(int argc,char **argv)
{
 char path[PATH_SIZE],template_path[PATH_SIZE],report[128],*raw;struct Window *window;int pi,ti,width,view;
 if(argc!=2 || !strstr(argv[1],"/Acceptance/") || strlen(argv[1])>250)return 20;
 strcpy(project_root,argv[1]);((struct Process *)FindTask(NULL))->pr_WindowPtr=(APTR)-1;
 join(template_path,project_root,".template");template_project=template_path;
 CHECK(seed(template_path,"Template","/* New project */\n"));
 join(alpha,project_root,"alpha");join(beta,project_root,"beta");starter_project=alpha;
 CHECK(seed(alpha,"Hello Amiga","/* Alpha main */\n"));CHECK(seed(beta,"Process tools","/* Beta main */\n"));
 join(path,alpha,"Tasks");CHECK(mkdir_safe(path));join(atask,path,"review");
 CHECK(seed(atask,"Review changes","/* Alpha task */\n"));
 join(path,beta,"Tasks");CHECK(mkdir_safe(path));join(btask,path,"review");
 CHECK(seed(btask,"Review changes","/* Beta task */\n"));
 MUIMasterBase=OpenLibrary("muimaster.library",21);IntuitionBase=(struct IntuitionBase *)OpenLibrary("intuition.library",37);
 GfxBase=(struct GfxBase *)OpenLibrary("graphics.library",37);DiskfontBase=OpenLibrary("diskfont.library",37);
 CHECK(MUIMasterBase && IntuitionBase && GfxBase && DiskfontBase);monitor_fixture=1;CHECK(build_ui());
 set(win,MUIA_Window_Title,"Termic: Navigation test");CHECK(workspace_open_initial());pump();
 window=(struct Window *)value(win,MUIA_Window_Window);CHECK(window);
 resize_window(window,1024,700);
 load_projects();CHECK(project_count==2);strcpy(project,alpha);load_tasks();pump();
 navigation_expand(beta,0);navigation_rebuild();pump();
 CHECK(row_contains(alpha,0,"[-] Hello Amiga") && row_contains(beta,0,"[+] Process tools"));
 CHECK(row_contains(alpha,1,"Main workspace") && row_index(atask,2)>=0 && row_index(btask,2)<0);
 CHECK(select_path(atask,2));CHECK(source_contains("Alpha task"));
 set(source,MUIA_TextEditor_Contents,"/* unsaved task edit */\n");set(source,MUIA_TextEditor_HasChanged,TRUE);
 set(prompt,MUIA_TextEditor_Contents,"Keep this task instruction.");set(prompt,MUIA_TextEditor_HasChanged,TRUE);
 CHECK(disclosure(alpha));CHECK(!navigation_is_expanded(alpha) && row_index(atask,2)<0);
 CHECK(!strcmp(current,atask) && source_contains("unsaved task edit") && value(source,MUIA_TextEditor_HasChanged));
 CHECK(value(prompt,MUIA_TextEditor_HasChanged));join(path,atask,"main.c");raw=read_text(path,SOURCE_LIMIT);CHECK(raw && !strstr(raw,"unsaved"));free(raw);
 CHECK(frame("collapsed"));
 CHECK(keyboard(0x4e));CHECK(row_index(atask,2)>=0 && !strcmp(current,atask));
 CHECK(keyboard(0x4f));CHECK(row_index(atask,2)<0 && source_contains("unsaved task edit"));
 CHECK(disclosure(alpha));CHECK(disclosure(beta));CHECK(row_index(btask,2)>=0);
 /* Duplicate task labels in two projects must select the correct drawer. */
 CHECK(select_path(btask,2));CHECK(!strcmp(project,beta) && source_contains("Beta task"));
 join(path,atask,"main.c");raw=read_text(path,SOURCE_LIMIT);CHECK(raw && strstr(raw,"unsaved task edit"));free(raw);
 join(path,atask,"task.txt");raw=read_text(path,8192);CHECK(raw && strstr(raw,"Keep this"));free(raw);
 set(source,MUIA_TextEditor_Contents,"/* refused edit */\n");set(source,MUIA_TextEditor_HasChanged,TRUE);
 fail_save=1;CHECK(!select_path(atask,2));CHECK(!strcmp(current,btask) && !strcmp(project,beta));
 CHECK(source_contains("refused edit") && value(source,MUIA_TextEditor_HasChanged));
 CHECK(value(navigation,MUIA_List_Active)==row_index(btask,2));fail_save=0;
 CHECK(select_path(atask,2));
 CHECK(disclosure(beta));CHECK(!navigation_is_expanded(beta));refresh_mcp_tasks();pump();
 CHECK(!navigation_is_expanded(beta) && !strcmp(current,atask));
 join(path,atask,"state.txt");CHECK(save_text(path,"Done",32));task_row(atask);pump();CHECK(row_contains(atask,2,"[Done]"));
 join(path,alpha,"name.txt");CHECK(save_text(path,"Hello Amiga renamed",120));navigation_update(alpha);pump();CHECK(row_contains(alpha,0,"Hello Amiga renamed"));
 /* Creating either kind of workspace reveals it and retains the existing branches. */
 workspace_form_open(1,NULL);set(workspace_form_title,MUIA_String_Contents,"New task");workspace_form_save();pump();CHECK(strstr(current,"/Tasks/new-task") && !strcmp(project,alpha));
 CHECK(value(navigation,MUIA_List_Active)==row_index(current,2));CHECK(!navigation_is_expanded(beta));
 workspace_form_open(0,NULL);set(workspace_form_title,MUIA_String_Contents,"New workspace");workspace_form_save();pump();CHECK(project_count==3 && strstr(current,"/new-workspace"));
 CHECK(row_index(current,1)>=0 && navigation_is_expanded(project));
 /* Renaming and scans must not change identity or select another branch. */
 pi=project_count;ti=task_count;refresh_mcp_tasks();pump();CHECK(project_count==pi && task_count==ti);
 CHECK(flow_open_task(atask));pump();CHECK(!strcmp(current,atask) && navigation_is_expanded(alpha));
 navigation_expand(beta,1);navigation_rebuild();pump();CHECK(frame("expanded"));
 set(source,MUIA_TextEditor_Contents,"/* resize edit */\n");set(source,MUIA_TextEditor_HasChanged,TRUE);
 workspace_select(UI_NAVIGATION);pump();resize_window(window,340,280);
 CHECK(window->Width<=340 && window->Height<=280 && layout_compact && navigation_visible);
 CHECK(_mheight(navigation)>30 && _mbottom(task_actions)<window->Height-window->BorderBottom);
 CHECK(frame("compact"));CHECK(source_contains("resize edit") && value(source,MUIA_TextEditor_HasChanged));
 workspace_select(UI_FILES);pump();CHECK(!navigation_visible);workspace_select(UI_NAVIGATION);pump();
 resize_window(window,1024,700);CHECK(!layout_compact && navigation_visible && source_contains("resize edit"));
 /* Every compact view remains reachable after removing the old Tasks entry. */
 for(width=340;width<=1024;width+=684) {
  resize_window(window,width,width==340?280:700);
  for(view=0;view<=UI_PROCESSORS;view++) {
   workspace_select(view);pump();
   CHECK(source_contains("resize edit") && value(source,MUIA_TextEditor_HasChanged));
   CHECK(navigation_visible==(!layout_compact || view==UI_NAVIGATION));
   if(view<5 || view==UI_PROCESSORS)CHECK(value(pages,MUIA_Group_ActivePage)==(view==UI_PROCESSORS?5:view));
  }
 }
 workspace_select(0);pump();
 /* Exercise input.device through the real registered MUI event handler too. */
 ti=disclosure_y(alpha);CHECK(ti>=0);
 snprintf(report,sizeof(report),"{\"x\":%ld,\"y\":%ld}",(long)(window->LeftEdge+_mleft(navigation)+5),(long)(window->TopEdge+ti));
 join(path,project_root,"pointer.json");CHECK(save_text(path,report,128));
 CHECK(frame("pointer"));CHECK(!navigation_is_expanded(alpha) && !strcmp(current,atask));
 CHECK(source_contains("resize edit") && value(source,MUIA_TextEditor_HasChanged));
 CHECK(frame("keyboard"));CHECK(navigation_is_expanded(alpha) && row_index(atask,2)>=0);
finish:
 navigation_clear();cli_view_cleanup();termic_monitor_close();if(app)MUI_DisposeObject(app);navigation_free_class();
 if(keyeditor_class)__termic_mui_unclass(MUIMasterBase,keyeditor_class);
 if(workspace_class)__termic_mui_unclass(MUIMasterBase,workspace_class);
 if(board_list_class)__termic_mui_unclass(MUIMasterBase,board_list_class);
 if(action_icon_class)__termic_mui_unclass(MUIMasterBase,action_icon_class);
 if(bodyfont)CloseFont(bodyfont);if(codefont)CloseFont(codefont);
 if(DiskfontBase)CloseLibrary(DiskfontBase);if(GfxBase)CloseLibrary((struct Library *)GfxBase);
 if(IntuitionBase)CloseLibrary((struct Library *)IntuitionBase);if(MUIMasterBase)CloseLibrary(MUIMasterBase);
 snprintf(report,sizeof(report),"%s line=%d closed=1",failed?"FAIL":"PASS",failed);
 join(path,argv[1],"window.result");save_text(path,report,128);return failed?20:0;
}
