/* Isolated hierarchy acceptance. No user preferences, workers or cloud calls. */
#define TERMIC_APP_BASE "TERMICVISIBILITYCHECK"
#define TERMIC_APP_TITLE "Termic visibility acceptance"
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
static void action(int id)
{DoMethod(app,MUIM_Application_ReturnID,id);pump();}
static void filter(int mode)
{set(navigation_filter,MUIA_Cycle_Active,mode);pump();}
static void press(Object *button)
{set(button,MUIA_Pressed,TRUE);set(button,MUIA_Pressed,FALSE);pump();}
static int menu_title(int id,const char *expected)
{return !strcmp((char *)value(menu_items[id],MUIA_Menuitem_Title),expected);}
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
 CHECK(!strcmp(workspace_views[UI_NAVIGATION],"Workspace"));
 set(win,MUIA_Window_Title,"Termic: Organisation test");CHECK(workspace_open_initial());pump();
 window=(struct Window *)value(win,MUIA_Window_Window);CHECK(window);
 resize_window(window,1024,700);
 load_projects();CHECK(project_count==2);strcpy(project,alpha);load_tasks();pump();
 navigation_expand(beta,1);navigation_rebuild();pump();CHECK(select_path(atask,2));
 CHECK(menu_title(NAV_HIDE_TASK,"Hide task") && menu_title(NAV_DELETE_TASK,"Delete task..."));
 set(source,MUIA_TextEditor_Contents,"/* retained edit */\n");set(source,MUIA_TextEditor_HasChanged,TRUE);
 set(prompt,MUIA_TextEditor_Contents,"Keep these instructions.");set(prompt,MUIA_TextEditor_HasChanged,TRUE);
 action(NAV_HIDE_TASK);CHECK(navigation_hidden(atask,0) && row_index(atask,2)<0);
 CHECK(!strcmp(current,atask) && source_contains("retained edit") && value(source,MUIA_TextEditor_HasChanged));
 CHECK(value(prompt,MUIA_TextEditor_HasChanged) && menu_title(NAV_HIDE_TASK,"Show task"));
 filter(NAV_HIDDEN);CHECK(row_contains(atask,2,"[Hidden]") && row_index(beta,0)<0);
 action(NAV_HIDE_TASK);CHECK(!navigation_hidden(atask,0) && row_index(atask,2)<0);
 filter(NAV_ACTIVE);CHECK(row_index(atask,2)>=0);
 fail_save=1;action(NAV_HIDE_PROJECT);CHECK(!navigation_hidden(alpha,1) && row_index(alpha,0)>=0);fail_save=0;
 action(NAV_HIDE_PROJECT);CHECK(navigation_hidden(alpha,1) && row_index(alpha,0)<0 && row_index(atask,2)<0);
 filter(NAV_HIDDEN);CHECK(row_index(alpha,0)>=0 && row_index(atask,2)>=0);
 CHECK(save_current());load_projects();pump();CHECK(navigation_hidden(alpha,1));
 navigation_expand(alpha,1);navigation_rebuild();CHECK(row_index(alpha,0)>=0 && row_index(atask,2)>=0);
 CHECK(select_path(atask,2));action(NAV_HIDE_PROJECT);filter(NAV_ACTIVE);
 /* Archive shares the Kanban state and refuses failed saves and queued work. */
 set(source,MUIA_TextEditor_Contents,"/* archive edit */\n");set(source,MUIA_TextEditor_HasChanged,TRUE);
 fail_save=1;action(NAV_ARCHIVE_TASK);CHECK(!navigation_archived(atask,0) && value(source,MUIA_TextEditor_HasChanged));fail_save=0;
 join(path,atask,".queued");CHECK(save_text(path,"1",8));action(NAV_ARCHIVE_TASK);CHECK(!navigation_archived(atask,0));CHECK(DeleteFile(path));
 action(NAV_ARCHIVE_TASK);CHECK(navigation_archived(atask,0) && row_index(atask,2)<0);
 CHECK(menu_title(NAV_ARCHIVE_TASK,"Restore task"));filter(NAV_ARCHIVED);CHECK(row_contains(atask,2,"[Archived]") && row_index(btask,2)<0);
 board_visible=1;board_refresh();CHECK(board_counts[BOARD_ARCHIVED]==1);
 action(NAV_ARCHIVE_TASK);CHECK(!navigation_archived(atask,0));filter(NAV_ACTIVE);CHECK(row_index(atask,2)>=0);
 /* Both queue bookkeeping and actual marker/CLI sessions protect child tasks. */
 CHECK(select_path(btask,2));task_flow.count=1;strcpy(task_flow.items[0].path,btask);task_flow.items[0].state=FLOW_QUEUED;
 action(NAV_ARCHIVE_PROJECT);CHECK(!navigation_archived(beta,1));action(NAV_DELETE_PROJECT);CHECK(!navigation_delete_window || !value(navigation_delete_window,MUIA_Window_Open));task_flow.count=0;
 join(path,btask,".busy");CHECK(save_text(path,"1",8));action(NAV_ARCHIVE_PROJECT);CHECK(!navigation_archived(beta,1));CHECK(DeleteFile(path));
 cli_views[0].session.port=(struct MsgPort *)1;strcpy(cli_views[0].session.directory,btask);cli_views[0].session.exited=0;
 pi=navigation_reserved(beta,1);memset(&cli_views[0],0,sizeof(cli_views[0]));CHECK(pi);
 action(NAV_ARCHIVE_PROJECT);CHECK(navigation_archived(beta,1) && row_index(beta,0)<0);
 filter(NAV_ARCHIVED);CHECK(row_contains(beta,0,"[Archived]") && row_index(btask,2)>=0 && !navigation_archived(btask,0));
 board_refresh();CHECK(board_counts[BOARD_ARCHIVED]==2);
 filter(NAV_ALL);CHECK(select_path(atask,2));action(NAV_HIDE_TASK);CHECK(row_contains(atask,2,"[Hidden]"));
 CHECK(frame("organise"));
 /* Cancel never writes; confirmation rechecks the captured target's busy state. */
 action(NAV_DELETE_TASK);CHECK(value(navigation_delete_window,MUIA_Window_Open));
 CHECK(!strcmp(navigation_delete_target,atask));
 CHECK(strstr((char *)value(navigation_delete_name,MUIA_Text_Contents),"Task: Review changes"));
 CHECK(strstr((char *)value(navigation_delete_name,MUIA_Text_Contents),"Workspace: Hello Amiga"));CHECK(frame("delete"));
 CHECK(!navigation_deleted(atask,0) && !value(navigation_delete_window,MUIA_Window_Open));
 action(NAV_DELETE_TASK);join(path,atask,".queued");CHECK(save_text(path,"1",8));press(navigation_delete_ok);CHECK(!navigation_deleted(atask,0));CHECK(DeleteFile(path));
 action(NAV_DELETE_TASK);fail_save=1;press(navigation_delete_ok);CHECK(!navigation_deleted(atask,0));fail_save=0;
 action(NAV_DELETE_TASK);press(navigation_delete_ok);CHECK(navigation_deleted(atask,0) && row_index(atask,2)<0);
 join(path,atask,"main.c");raw=read_text(path,SOURCE_LIMIT);CHECK(raw && strstr(raw,"archive edit"));free(raw);
 filter(NAV_TRASH);CHECK(row_contains(atask,2,"[Trash]") && row_index(beta,0)<0);
 CHECK(menu_title(NAV_DELETE_TASK,"Restore task from Trash"));board_refresh();
 for(pi=0;pi<board_count;pi++)CHECK(strcmp(board_paths[pi],atask));
 action(NAV_DELETE_TASK);CHECK(!navigation_deleted(atask,0) && navigation_hidden(atask,0));
 filter(NAV_ACTIVE);CHECK(row_index(atask,2)<0);filter(NAV_ALL);CHECK(row_index(atask,2)>=0);action(NAV_HIDE_TASK);
 /* Project deletion preserves every child's metadata and original source. */
 CHECK(select_path(btask,2));action(NAV_DELETE_PROJECT);CHECK(value(navigation_delete_window,MUIA_Window_Open));press(navigation_delete_ok);
 CHECK(navigation_deleted(beta,1) && navigation_archived(beta,1) && row_index(beta,0)<0);
 filter(NAV_TRASH);CHECK(row_index(beta,0)>=0 && row_index(btask,2)>=0);
 board_refresh();for(pi=0;pi<board_count;pi++)CHECK(strncmp(board_paths[pi],beta,strlen(beta)));
 action(NAV_DELETE_PROJECT);CHECK(!navigation_deleted(beta,1) && navigation_archived(beta,1));
 filter(NAV_ARCHIVED);CHECK(row_index(btask,2)>=0);action(NAV_ARCHIVE_PROJECT);CHECK(!navigation_archived(beta,1));
 filter(NAV_ACTIVE);CHECK(row_index(beta,0)>=0 && row_index(btask,2)>=0);
 /* Main workspace flags are independent from its containing project. */
 CHECK(select_path(beta,1));action(NAV_HIDE_TASK);CHECK(navigation_hidden(beta,0) && !navigation_hidden(beta,1));
 CHECK(row_index(beta,0)>=0 && row_index(beta,1)<0 && row_index(btask,2)>=0);action(NAV_HIDE_TASK);
 action(NAV_ARCHIVE_TASK);CHECK(navigation_archived(beta,0) && !navigation_archived(beta,1) && row_index(btask,2)>=0);action(NAV_ARCHIVE_TASK);
 action(NAV_DELETE_TASK);press(navigation_delete_ok);CHECK(navigation_deleted(beta,0) && !navigation_deleted(beta,1) && row_index(btask,2)>=0);action(NAV_DELETE_TASK);
 /* A Kanban archive/restore immediately updates the navigation filter. */
 board_set_state(btask,BOARD_ARCHIVED);CHECK(row_index(btask,2)<0);board_set_state(btask,BOARD_BACKLOG);CHECK(row_index(btask,2)>=0);
 CHECK(select_path(atask,2));action(NAV_HIDE_TASK);filter(NAV_HIDDEN);
 workspace_select(UI_NAVIGATION);pump();resize_window(window,340,280);
 CHECK(window->Width==340 && window->Height==280 && _mheight(navigation)>30);
 CHECK(_mbottom(task_actions)<window->Height-window->BorderBottom);CHECK(frame("compact"));
 action(NAV_HIDE_TASK);filter(NAV_ACTIVE);CHECK(row_index(atask,2)>=0);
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
