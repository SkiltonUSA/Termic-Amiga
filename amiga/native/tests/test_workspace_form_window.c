/* Isolated hierarchy acceptance. No user preferences, workers or cloud calls. */
#define TERMIC_APP_BASE "TERMICWORKSPACECHECK"
#define TERMIC_APP_TITLE "Termic Workspace acceptance"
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
static int fail_save,failed,fail_description;
static char alpha[PATH_SIZE],beta[PATH_SIZE],atask[PATH_SIZE],btask[PATH_SIZE];
static int owned(const char *path)
{return !strncmp(path,project_root,strlen(project_root)) && path[strlen(project_root)]=='/';}
char *fixture_read(const char *path,size_t limit)
{return owned(path) && !(fail_description && strstr(path,"/task.txt"))?read_text(path,limit):NULL;}
int fixture_save(const char *path,const char *text,size_t limit)
{return owned(path) && !fail_save?save_text(path,text,limit):0;}
int fixture_profiles(struct AgentProfiles *p){profiles_defaults(p);profile_add(p,5,-1);profile_add(p,6,-1);return 1;}
#define CHECK(x) do{if(!(x)){failed=__LINE__;goto finish;}}while(0)
static void pump(void)
{
 ULONG id,signals;int i;
 for(i=0;i<3;i++) {
  while((id=DoMethod(app,MUIM_Application_NewInput,&signals))!=0) {
   if(id==APP_ICONIFY){iconify_workspace();continue;}
   if(id==NAV_SELECT || id==NAV_TOGGLE || (id>=NAV_FILTER && id<=NAV_DELETE_CANCEL))navigation_event(id);
   else if(id>=GT_OPEN && id<=PR_CLOSE)git_event(id);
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
static void action(int id)
{DoMethod(app,MUIM_Application_ReturnID,id);pump();}
static void filter(int mode)
{set(navigation_filter,MUIA_Cycle_Active,mode);pump();}
static void press(Object *button)
{set(button,MUIA_Pressed,TRUE);set(button,MUIA_Pressed,FALSE);pump();}
static int menu_title(int id,const char *expected)
{return !strcmp((char *)value(menu_items[id],MUIA_Menuitem_Title),expected);}
static int field_is(Object *field,const char *text)
{return !strcmp((char *)value(field,MUIA_String_Contents),text);}
static int file_has(const char *base,const char *name,const char *text)
{char path[PATH_SIZE],*raw;int ok;join(path,base,name);raw=read_text(path,8192);ok=raw && strstr(raw,text)!=NULL;free(raw);return ok;}
static int add_task_pointer(const char *parent)
{
 struct IntuiMessage im;int y=disclosure_y(parent);if(y<0)return 0;
 memset(&im,0,sizeof(im));im.Class=IDCMP_MOUSEBUTTONS;im.Code=SELECTDOWN;
 im.MouseX=_mleft(navigation)+navigation_add_offset(navigation_row(row_index(parent,0)))+5;im.MouseY=y;
 if(!navigation_pointer(&im))return 0;pump();return 1;
}
static Object *menu_child(Object *parent,ULONG attribute,const char *title)
{
 struct MinList *list;APTR state;Object *child;char *name;
 if(!parent)return NULL;list=(struct MinList *)value(parent,MUIA_Family_List);if(!list)return NULL;
 state=list->mlh_Head;
 while((child=NextObject(&state))) {
  name=(char *)value(child,attribute);
  if(name && name!=(char *)NM_BARLABEL && !strcmp(name,title))return child;
 }
 return NULL;
}
static Object *mui_menu(Object *window,const char *name)
{
 Object *strip=(Object *)value(window,MUIA_Window_Menustrip);
 if(!strip)strip=(Object *)value(app,MUIA_Application_Menustrip);
 return menu_child(strip,MUIA_Menu_Title,name);
}
static Object *mui_item(Object *window,const char *name,const char *title)
{return menu_child(mui_menu(window,name),MUIA_Menuitem_Title,title);}
static int menu_target(struct Window *window)
{
 char path[PATH_SIZE],text[256];
 snprintf(text,sizeof(text),"{\"menu_x\":20,\"menu_y\":%d,\"cancel_x\":%d,\"cancel_y\":%d}",
  window->WScreen->BarHeight/2,window->WScreen->Width-2,window->WScreen->Height-2);
 join(path,project_root,"menu-target.json");return save_text(path,text,sizeof(text));
}
int main(int argc,char **argv)
{
 char path[PATH_SIZE],template_path[PATH_SIZE],report[128],*raw,created[PATH_SIZE],child[PATH_SIZE],preserved_c[128];
 struct Window *window,*dialog;int i,before;
 if((argc!=2 && argc!=3) || !strstr(argv[1],"/Acceptance/") || strlen(argv[1])>250)return 20;
 strcpy(project_root,argv[1]);((struct Process *)FindTask(NULL))->pr_WindowPtr=(APTR)-1;
 join(template_path,project_root,".template");template_project=template_path;
 CHECK(seed(template_path,"Template","/* New workspace */\n"));
 join(alpha,project_root,"alpha");join(beta,project_root,"beta");starter_project=alpha;
 CHECK(seed(alpha,"Hello Amiga","/* Alpha main */\n"));CHECK(seed(beta,"Process tools","/* Beta main */\n"));
 join(path,alpha,"Tasks");CHECK(mkdir_safe(path));join(atask,path,"review");CHECK(seed(atask,"Review changes","/* Alpha task */\n"));
 join(path,beta,"Tasks");CHECK(mkdir_safe(path));join(btask,path,"review");CHECK(seed(btask,"Review changes","/* Beta task */\n"));
 MUIMasterBase=OpenLibrary("muimaster.library",21);IntuitionBase=(struct IntuitionBase *)OpenLibrary("intuition.library",37);
 GfxBase=(struct GfxBase *)OpenLibrary("graphics.library",37);DiskfontBase=OpenLibrary("diskfont.library",37);
 CHECK(MUIMasterBase && IntuitionBase && GfxBase && DiskfontBase);monitor_fixture=1;CHECK(build_ui());
 set(win,MUIA_Window_Title,"Termic: Workspace test");CHECK(workspace_open_initial());pump();
 window=(struct Window *)value(win,MUIA_Window_Window);CHECK(window);resize_window(window,1024,700);
 load_projects();strcpy(project,alpha);load_tasks();pump();navigation_expand(beta,1);navigation_rebuild();pump();
 if(argc==3 && !strcmp(argv[2],"menus"))goto menu_checks;
 if(argc==3 && !strcmp(argv[2],"rust")){strcpy(current,alpha);set(source,MUIA_TextEditor_Contents,"/* New workspace */");goto rust_checks;}
 CHECK(!projectname && !taskname);CHECK(row_contains(alpha,0,"< \33bHello Amiga\33n [+]"));
 CHECK(row_contains(atask,2,"      Review changes"));
 CHECK(!row_contains(atask,2,"[Ready]") && !row_contains(alpha,1,"[Ready]"));
 CHECK(disclosure(beta));CHECK(row_contains(beta,0,"> \33bProcess tools\33n [+]"));CHECK(row_index(btask,2)<0);
 CHECK(frame("sidebar"));
 /* Documentation overview uses production rendering and synthetic content.
    Restore the fixture state before continuing the functional flow. */
 workspace_select(1);
 set(heading,MUIA_Text_Contents,"Hello Amiga / Main workspace");
 set(source,MUIA_TextEditor_Contents,"/* Hello Amiga: documentation example */\n#include <stdio.h>\n\nint main(void)\n{\n    puts(\"Hello from Termic Amiga!\");\n    return 0;\n}\n");
 set(source,MUIA_TextEditor_HasChanged,FALSE);colour_pending=1;colour_delay=0;editor_recolour();
 set(cli_directory,MUIA_Text_Contents,"Work:Projects/HelloAmiga");
 set(cli_output,MUIA_TextEditor_Contents,"\033P[E6EDF3]Example CLI transcript\n\n> Echo Hello Amiga\nHello Amiga\n\nShell / MicroPython\nOptional Pi Python 3\n");
 set(status,MUIA_Text_Contents,"Documentation example. Synthetic workspaces, source and CLI transcript.");pump();
 CHECK(frame("overview"));
 set(source,MUIA_TextEditor_Contents,"/* Alpha main */\n");set(source,MUIA_TextEditor_HasChanged,FALSE);
 set(cli_output,MUIA_TextEditor_Contents,"");set(heading,MUIA_Text_Contents,alpha);workspace_select(0);pump();
 /* New form: URL suggests a title, but never overwrites a user title. Cancel writes nothing. */
 before=project_count;action(WF_OPEN);CHECK(value(workspace_form_window,MUIA_Window_Open));
 CHECK(value(win,MUIA_Window_Sleep));
 set(workspace_form_repository,MUIA_String_Contents,"https://github.com/acme/hello-amiga.git");pump();
 CHECK(field_is(workspace_form_title,"hello-amiga"));
 set(workspace_form_title,MUIA_String_Contents,"Hello Amiga tools");
 set(workspace_form_repository,MUIA_String_Contents,"https://github.com/acme/amiga-tools");pump();
 CHECK(field_is(workspace_form_title,"Hello Amiga tools"));
 set(workspace_form_profile,MUIA_Cycle_Active,2);pump();
 CHECK(profile_live.items[workspace_form_profile_index()].kind==5);
 set(workspace_form_model,MUIA_String_Contents,"fixture-codex-model");
 set(workspace_form_description,MUIA_TextEditor_Contents,"Build an Amiga utility that lists tasks and reports available memory.\nUse MUI 5 controls and document the build steps.");
 CHECK(frame("workspace"));
 /* The harness sends real Escape; no synthetic repository is contacted. */
 CHECK(!value(workspace_form_window,MUIA_Window_Open) && !value(win,MUIA_Window_Sleep));
 CHECK(project_count==before);
 action(WF_OPEN);press(workspace_form_ok);CHECK(value(workspace_form_window,MUIA_Window_Open));
 CHECK(strstr((char *)value(workspace_form_error,MUIA_Text_Contents),"Enter a name"));
 set(workspace_form_title,MUIA_String_Contents,"New utility");
 set(workspace_form_repository,MUIA_String_Contents,"https://github.com/acme/repo/tree/main");pump();
 press(workspace_form_ok);CHECK(project_count==before && value(workspace_form_window,MUIA_Window_Open));
 set(workspace_form_repository,MUIA_String_Contents,"");pump();
 set(workspace_form_description,MUIA_TextEditor_Contents,"Test a local utility.");
 fail_save=1;press(workspace_form_ok);CHECK(project_count==before && value(workspace_form_window,MUIA_Window_Open));fail_save=0;
 press(workspace_form_ok);CHECK(!value(workspace_form_window,MUIA_Window_Open));
 CHECK(project_count==before+1 && strstr(current,"/new-utility"));strcpy(created,current);
 CHECK(file_has(created,"name.txt","New utility") && file_has(created,"task.txt","Test a local utility."));
 CHECK(file_has(created,"agent-profile","tiny") && file_has(created,".agent-model.json","tiny-2.1"));
 /* The row [+] targets its own Workspace even when another task is selected. */
 CHECK(select_path(btask,2)==0); /* collapsed beta has no visible child */
 i=disclosure_y(alpha);CHECK(i>=0);
 snprintf(report,sizeof(report),"{\"x\":%d,\"y\":%d}",
     window->LeftEdge+_mleft(navigation)+navigation_add_offset(navigation_row(row_index(alpha,0)))+5,
     window->TopEdge+i);
 join(path,project_root,"pointer.json");CHECK(save_text(path,report,128));CHECK(frame("add-click"));
 snprintf(report,sizeof(report),"open=%lu current=%s",value(workspace_form_window,MUIA_Window_Open),FilePart(current));
 join(path,project_root,"add-result.txt");save_text(path,report,128);
 CHECK(value(workspace_form_window,MUIA_Window_Open));
 CHECK(!strcmp(workspace_form_parent,alpha) && value(workspace_form_mode,MUIA_Cycle_Active)==1);
 set(workspace_form_title,MUIA_String_Contents,"Build utility");
 set(workspace_form_description,MUIA_TextEditor_Contents,"Build the utility and report compiler diagnostics.");
 set(workspace_form_profile,MUIA_Cycle_Active,2);pump();set(workspace_form_model,MUIA_String_Contents,"fixture-codex-model");
 CHECK(frame("task"));press(workspace_form_ok);
 CHECK(!strcmp(project,alpha) && strstr(current,"/Tasks/build-utility"));strcpy(child,current);
 CHECK(file_has(child,"main.c","Alpha main"));CHECK(file_has(child,".agent-model.json","fixture-codex-model"));
 join(path,child,"helper.c");CHECK(save_text(path,"/* Helper source */\n",128));
 refresh_files();open_file("helper.c");set(source,MUIA_TextEditor_CursorX,4);
 /* Double-click opens editable details; names change without moving drawers. */
 action(WF_EDIT);CHECK(value(workspace_form_window,MUIA_Window_Open));
 CHECK(value(workspace_form_mode,MUIA_Cycle_Active)==2 && field_is(workspace_form_model,"fixture-codex-model"));
 set(workspace_form_title,MUIA_String_Contents,"Compile utility");
 set(workspace_form_description,MUIA_TextEditor_Contents,"Compile and review warnings.");press(workspace_form_ok);
 CHECK(!strcmp(current,child) && row_contains(child,2,"Compile utility"));
 CHECK(!strcmp(opened,"helper.c") && source_contains("Helper source") && value(source,MUIA_TextEditor_CursorX)==4);
 CHECK(file_has(child,"task.txt","Compile and review warnings."));
 CHECK(!strcmp(profile_live.items[3].model,""));
 /* Busy work refuses edits; cancelling retains previous metadata. */
 action(WF_EDIT);set(workspace_form_title,MUIA_String_Contents,"Must not save");
 join(path,child,".queued");CHECK(save_text(path,"1",8));press(workspace_form_ok);
 CHECK(value(workspace_form_window,MUIA_Window_Open) && file_has(child,"name.txt","Compile utility"));CHECK(DeleteFile(path));press(workspace_form_cancel);
 /* Unreadable descriptions cannot be replaced with an empty draft. */
 fail_description=1;action(WF_EDIT);CHECK(value(workspace_form_ok,MUIA_Disabled));
 fail_description=0;press(workspace_form_cancel);CHECK(file_has(child,"task.txt","Compile and review warnings."));
 /* Bottom + also provides Add Task and Edit Selected. */
 action(WF_OPEN);set(workspace_form_mode,MUIA_Cycle_Active,2);pump();CHECK(field_is(workspace_form_title,"Compile utility"));press(workspace_form_cancel);
 workspace_form_open(2,alpha);pump();set(workspace_form_title,MUIA_String_Contents,"Amiga tools");
 set(workspace_form_description,MUIA_TextEditor_Contents,"Workspace description.");press(workspace_form_ok);
 CHECK(!strcmp(current,child) && row_contains(alpha,0,"Amiga tools") && file_has(alpha,"task.txt","Workspace description."));
 /* Title collisions get their own drawer. */
 action(WF_OPEN);set(workspace_form_title,MUIA_String_Contents,"New utility");press(workspace_form_ok);
 CHECK(strcmp(current,created) && strstr(current,"/new-utility-2"));
rust_checks:
 /* Optional Pi Rust: create without replacing C, refuse existing/busy targets. */
 action(PR_OPEN);CHECK(value(rust_window,MUIA_Window_Open));
 dialog=(struct Window *)value(rust_window,MUIA_Window_Window);CHECK(dialog);
 snprintf(report,sizeof(report),"width=%d height=%d min=%d max=%d",dialog->Width,dialog->Height,dialog->MinWidth,dialog->MaxWidth);
 join(path,project_root,"rust-size.txt");save_text(path,report,128);
 CHECK(frame("rust"));CHECK(dialog->Width>=440);
 join(path,current,"main.c");raw=read_text(path,128);CHECK(raw && *raw);strcpy(preserved_c,raw);free(raw);
 fail_save=1;press(rust_create);fail_save=0;
 CHECK(!file_has(current,"Cargo.toml","[package]"));
 press(rust_create);CHECK(file_has(current,"Cargo.toml","termic_app"));
 CHECK(file_has(current,"src/main.rs","Hello from Termic"));CHECK(file_has(current,"main.c",preserved_c));
 join(path,current,"src/main.rs");CHECK(save_text(path,"fn main() {} // preserved",1024));
 press(rust_create);CHECK(file_has(current,"src/main.rs","preserved"));
 CHECK(strstr((char *)value(rust_note,MUIA_Text_Contents),"no files replaced"));
 join(path,current,".queued");CHECK(save_text(path,"1",8));press(rust_status);
 CHECK(value(rust_window,MUIA_Window_Open));CHECK(strstr((char *)value(rust_note,MUIA_Text_Contents),"idle task"));CHECK(DeleteFile(path));
 dialog=(struct Window *)value(rust_window,MUIA_Window_Window);CHECK(dialog);
 ChangeWindowBox(dialog,0,20,340,280);pump();ChangeWindowBox(dialog,0,20,340,280);pump();
 CHECK(dialog->Width==340 && dialog->Height<=280);CHECK(frame("rust-compact"));action(PR_CLOSE);
 if(argc==3)goto finish;
 workspace_select(UI_NAVIGATION);pump();resize_window(window,340,280);CHECK(window->Width<=340 && window->Height<=280);
 CHECK(_mheight(navigation)>30 && _mbottom(project_actions)<window->Height-window->BorderBottom);
 action(WF_OPEN);dialog=(struct Window *)value(workspace_form_window,MUIA_Window_Window);CHECK(dialog);
 ChangeWindowBox(dialog,0,20,340,280);pump();ChangeWindowBox(dialog,0,20,340,280);pump();
 CHECK(dialog->Width<=340 && dialog->Height<=280);
 CHECK(_mbottom(workspace_form_ok)<dialog->Height-dialog->BorderBottom);
 CHECK(frame("compact"));press(workspace_form_cancel);
 goto finish;
menu_checks:
 /* MUI 5 can render its own screen bar without Window->MenuStrip. */
 CHECK(mui_menu(win,"Workspace") && mui_menu(win,"Edit") && mui_menu(win,"Task"));
 CHECK(mui_menu(win,"View") && mui_menu(win,"Tools") && mui_menu(win,"Settings") && mui_menu(win,"Help"));
 CHECK(mui_item(win,"Tools","Pi Rust...") && mui_item(win,"Tools","Pi console..."));
 CHECK(!mui_item(win,"View","Pi console..."));
 menu_enabled(SAVE,0);CHECK(!value(mui_item(win,"Workspace","Save"),MUIA_Menuitem_Enabled));
 ChangeWindowBox(window,0,window->WScreen->BarHeight+1,window->WScreen->Width,window->WScreen->Height-window->WScreen->BarHeight-1);pump();
 set(win,MUIA_Window_ActiveObject,NULL);
 CHECK(menu_target(window));CHECK(frame("menu-main"));
 /* The driver cancels the mouse menu, then sends its real Amiga-G command. */
 CHECK(value(git_window,MUIA_Window_Open));action(GT_CLOSE);
 menu_enabled(SAVE,1);CHECK(value(mui_item(win,"Workspace","Save"),MUIA_Menuitem_Enabled));
 action(PR_OPEN);dialog=(struct Window *)value(rust_window,MUIA_Window_Window);CHECK(dialog);
 CHECK(!value(rust_window,MUIA_Window_NoMenus));
 CHECK(mui_menu(rust_window,"Workspace") && mui_menu(rust_window,"Settings") && mui_menu(rust_window,"Help"));
 CHECK(!mui_menu(rust_window,"Task") && !mui_menu(rust_window,"Edit"));
 CHECK(!mui_item(rust_window,"Workspace","Save") && !mui_item(rust_window,"Workspace","Quit"));
 CHECK(menu_target(dialog));CHECK(frame("menu-utility"));
 CHECK(value(rust_window,MUIA_Window_Open));
 set(source,MUIA_TextEditor_Contents,"/* Unsaved menu fixture */");
 CHECK(frame("menu-iconify"));
 CHECK(value(app,MUIA_Application_Iconified));CHECK(!value(win,MUIA_Window_Window));
 set(app,MUIA_Application_Iconified,FALSE);pump();
 CHECK(value(win,MUIA_Window_Window) && value(rust_window,MUIA_Window_Window));
 CHECK(source_contains("Unsaved menu fixture"));CHECK(!file_has(current,opened,"Unsaved menu fixture"));
 action(PR_CLOSE);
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
