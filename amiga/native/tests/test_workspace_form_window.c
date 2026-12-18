/* Isolated hierarchy acceptance. No user preferences, workers or cloud calls. */
static char fixture_panel[384],fixture_start[384],fixture_profiles_dir[384],fixture_temp[384];
static char fixture_queue[384];
#define QUEUE_FILE fixture_queue
#define APP_PROFILES fixture_profiles_dir
#define APP_TEMP_ROOT fixture_temp
#define APP_START_FILE fixture_start
#define PANEL_FILE fixture_panel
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
static int fail_save,failed,fail_description,fixture_reads;
static char alpha[PATH_SIZE],beta[PATH_SIZE],atask[PATH_SIZE],btask[PATH_SIZE];
static int owned(const char *path)
{return !strncmp(path,project_root,strlen(project_root)) && path[strlen(project_root)]=='/';}
char *fixture_read(const char *path,size_t limit)
{
 fixture_reads++;
 if(!strcmp(path,"Termic:Prompts/defaults.json") || !strcmp(path,"Termic:Config/prompts.json") || !strcmp(path,"ENV:Termic/prompts.json")){
  const char *data=strstr(path,"defaults.json")?
    "[{\"id\":\"builtin:one\",\"title\":\"Build\",\"body\":\"Build code\"},{\"id\":\"builtin:two\",\"title\":\"Review\",\"body\":\"Review code\"}]":"{}";
  char *copy=malloc(strlen(data)+1);if(copy)strcpy(copy,data);return copy;
 }
 return owned(path) && !(fail_description && strstr(path,"/task.txt"))?read_text(path,limit):NULL;}
int fixture_save(const char *path,const char *text,size_t limit)
{return owned(path) && !fail_save?save_text(path,text,limit):0;}
int fixture_profiles(struct AgentProfiles *p){profiles_defaults(p);profile_add(p,5,-1);profile_add(p,6,-1);return 1;}
#define CHECK(x) do{if(!(x)){failed=__LINE__;goto finish;}}while(0)
static void pump(void)
{
 ULONG id,signals;int i;
 for(i=0;i<3;i++) {
  while((id=DoMethod(app,MUIM_Application_NewInput,&signals))!=0) {
   if(bar_event(id))continue;
   if(id==APP_ICONIFY){iconify_workspace();continue;}
   if(id==NAV_SELECT || id==NAV_TOGGLE || (id>=NAV_FILTER && id<=NAV_DELETE_CANCEL))navigation_event(id);
   else if(id>=SP_OPEN && id<=SP_PREVIEW)pad_event(id);
   else if(id==PI_MODE_CHANGE)pi_event(id);
   else if(id>=AP_OPEN && id<=AP_CLOSE)ap_event(id);
   else if(id>=PV_OPEN && id<=PV_CLOSE)pv_event(id);
   else if(id>=LM_OPEN && id<=LM_CLOSE)lm_event(id);
   else if(id>=RG_OPEN && id<=RG_CANCEL)rg_event(id);
   else if(id>=GT_OPEN && id<=GR_CLOSE)git_event(id);
   else if(id>=WF_OPEN && id<=WF_CLOSE)workspace_form_event(id);
   else if(id>=PL_OPEN && id<=PL_INSERT)prompts_event(id);
   else if(id>=QO_OPEN && id<=QO_CLOSE)quick_event(id);
   else if(id>=TAB_FIRST && id<=TAB_CLOSE)tab_event(id);
   else if(id==CHAT_CHANGE || id==CHAT_NEXT)chat_change(id);
   else if(id>=COMPARE_OPEN && id<=COMPARE_CLOSE)compare_event(id);
   else if(id>=AT_FIRST && id<=AT_DISMISS)agent_tab_event(id);
   else if(id==ED_COMPLETE)complete_identifier();
   else workspace_event(id);
  }
  workspace_layout();if(rg_choices)rg_layout();Delay(2);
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
 struct Window *window,*dialog;int i,before,light=argc==3 && !strcmp(argv[2],"light");
 int setup=argc==3 && !strcmp(argv[2],"setup");
 char last[PATH_SIZE];
 if((argc!=2 && argc!=3) || !strstr(argv[1],"/Acceptance/") || strlen(argv[1])>250)return 20;
 strcpy(project_root,argv[1]);((struct Process *)FindTask(NULL))->pr_WindowPtr=(APTR)-1;
 join(fixture_panel,project_root,".test-layout");
 join(template_path,project_root,".template");template_project=template_path;
 CHECK(seed(template_path,"Template","/* New workspace */\n"));
 join(alpha,project_root,"alpha");join(beta,project_root,"beta");starter_project=alpha;
 CHECK(seed(alpha,"Hello Amiga","/* Alpha main */\n"));CHECK(seed(beta,"Process tools","/* Beta main */\n"));
 join(path,alpha,"Tasks");CHECK(mkdir_safe(path));join(atask,path,"review");CHECK(seed(atask,"Review changes","/* Alpha task */\n"));
 join(path,beta,"Tasks");CHECK(mkdir_safe(path));join(btask,path,"review");CHECK(seed(btask,"Review changes","/* Beta task */\n"));
 MUIMasterBase=OpenLibrary("muimaster.library",21);IntuitionBase=(struct IntuitionBase *)OpenLibrary("intuition.library",37);
 GfxBase=(struct GfxBase *)OpenLibrary("graphics.library",37);DiskfontBase=OpenLibrary("diskfont.library",37);
 if(setup){
  join(last,project_root,".test-last-workspace");
  panels_startup(last);CHECK(!panels.setup && !layout_unrecognized);
 }
 if(light){
  CHECK(save_text(fixture_panel,"1 1 1 1 1 24 70 22 80 120",96));
  panels_load();CHECK(light_editor && panels.setup && panels.nav==24 && panels.lower==120);
 }
 CHECK(MUIMasterBase && IntuitionBase && GfxBase && DiskfontBase);monitor_fixture=1;CHECK(build_ui());
 set(win,MUIA_Window_Title,"Termic: Workspace test");CHECK(workspace_open_initial());pump();
 window=(struct Window *)value(win,MUIA_Window_Window);CHECK(window);resize_window(window,1024,700);
 load_projects();strcpy(project,alpha);load_tasks();pump();navigation_expand(beta,1);navigation_rebuild();pump();
 if(argc==3 && !strcmp(argv[2],"bar")){
  Object *popup,*menu,*item;int j;
  const char *titles[]={"Workspace","Edit","Task","View","Tools","Settings","Help"};
  workspace_select(1);pump();set(win,MUIA_Window_ActiveObject,source);
  set(source,MUIA_TextEditor_Contents,"/* Local changes remain in the editor. */\nint main(void) { return 0; }\n");
  update_menus();
  for(j=0;j<BAR_COUNT;j++){
   CHECK(!strcmp((char *)value(bar_buttons[j],MUIA_Text_Contents),titles[j]));
   CHECK(_mwidth(bar_buttons[j])>12 && _mheight(bar_buttons[j])>=12);
   popup=bar_popup(j);CHECK(popup);
   menu=menu_child(popup,MUIA_Menu_Title,titles[j]);CHECK(menu);
   if(j==1){
    item=menu_child(menu,MUIA_Menuitem_Title,"Copy");CHECK(item && !value(item,MUIA_Menuitem_Enabled));
    item=menu_child(menu,MUIA_Menuitem_Title,"Quick Open...");
    CHECK(item && value(item,MUIA_UserData)==QO_OPEN && value(item,MUIA_Menuitem_Enabled));
   }
   MUI_DisposeObject(popup);
  }
  CHECK(frame("bar"));
  resize_window(window,340,280);CHECK(window->Width<=340 && window->Height<=280);
  CHECK(_mright(bar_buttons[6])<window->Width && _mbottom(bar_buttons[0])<_mtop(workspace_view));
  CHECK(value(workspace_small_actions,MUIA_ShowMe) && !value(workspace_extra,MUIA_ShowMe));
  CHECK(!strcmp((char *)value(tab_caption[4],MUIA_Text_Contents),"CPU"));
  CHECK(_mright(compact_save)<window->Width && !value(compact_save,MUIA_Disabled));
  CHECK(frame("bar-small"));
  resize_window(window,1024,700);CHECK(source_contains("Local changes remain"));
  CHECK(!strcmp((char *)value(tab_caption[4],MUIA_Text_Contents),"Processors"));
  CHECK(!file_has(current,"main.c","Local changes remain"));
  join(path,project_root,"window.ready");CHECK(save_text(path,"bar-popup",64));
  press(bar_buttons[3]);
  CHECK(source_contains("Local changes remain"));goto finish;
 }
 if(argc==3 && !strcmp(argv[2],"profiles")){
  char pending[180],*wire,rev[41];
  cJSON *request,*opts;
  const char *response="{\"profile\":\"work\",\"scope\":\"layout\",\"revision\":\"0123456789abcdef0123456789abcdef01234567\",\"data\":\"1 1 0 1 1 31 60 23 100 100\"}";
  CHECK(mui_item(win,"Settings","Application profiles..."));
  join(fixture_start,project_root,".next-profile");join(fixture_profiles_dir,project_root,"Profiles");
  join(fixture_temp,project_root,"ProfilesTmp");
  CHECK(app_select("Home") && app_prepare());
  CHECK(file_has(app_profile.starter,"main.c","New workspace"));
  CHECK(save_text(app_profile.last,"home workspace",80));
  CHECK(app_select("Work") && app_prepare() && !exists(app_profile.last));
  CHECK(!strcmp(APP_ID,"work") && file_has(app_profile.starter,"main.c","New workspace"));
  keymap_load();action(AP_OPEN);CHECK(ap_window && value(ap_window,MUIA_Window_Open));
  CHECK(value(ap_list,MUIA_List_Entries)==3 && value(ap_apply,MUIA_Disabled));
  set(ap_name,MUIA_String_Contents,"../escape");action(AP_NEXT);CHECK(!exists(fixture_start));
  set(ap_name,MUIA_String_Contents,"Home");action(AP_NEXT);
  CHECK(file_has(project_root,".next-profile","home") && !strcmp(APP_ID,"work"));
  wire=ap_wire("layout",0);CHECK(wire);request=cJSON_Parse(wire);free(wire);CHECK(request);
  opts=cJSON_GetObjectItem(request,"options");
  CHECK(ui_record(opts,response));cJSON_Delete(request);
  action(AP_SCOPE);CHECK(!value(ap_apply,MUIA_Disabled));
  dialog=(struct Window *)value(ap_window,MUIA_Window_Window);CHECK(dialog);
  resize_window(dialog,340,280);CHECK(dialog->Width<=340 && dialog->Height<=280);
  CHECK(_mbottom(ap_notice)<dialog->Height && _mheight(ap_list)>28);
  CHECK(frame("profiles"));
  fail_save=1;before=panels.right;action(AP_APPLY);CHECK(panels.right==before);fail_save=0;
  action(AP_APPLY);CHECK(!panels.right && panels.light && value(ap_apply,MUIA_Disabled));
  ui_sync_path(pending,"layout",0);raw=read_text(pending,40);CHECK(raw && ui_revision(raw));strcpy(rev,raw);free(raw);
  wire=ap_wire("layout",1);CHECK(wire && strstr(wire,rev) && !strstr(wire,project_root));
  join(path,project_root,"layout.publish");CHECK(save_text(path,wire,4096));free(wire);
  wire=ap_wire("keys",1);CHECK(wire && strstr(wire,"bindings"));
  join(path,project_root,"keys.publish");CHECK(save_text(path,wire,4096));free(wire);
  action(AP_CLOSE);
  {int n=1;char **args=argv;CHECK(app_startup(&n,&args));}
  CHECK(!strcmp(APP_ID,"home") && exists(app_profile.last));
  ui_sync_path(pending,"layout",0);CHECK(!exists(pending));
  CHECK(app_select("default"));goto finish;
 }
 if(argc==3 && !strcmp(argv[2],"preview")){
  const char *html="<h1>Workbench build notes</h1><p>Native tools for the A4000TX &amp; TF4060.</p>"
    "<h2>Before the next run</h2><ul><li>Check the Pi connection</li><li>Save the current task</li>"
    "<li>Run the native compiler</li></ul><blockquote>Keep a copy of the last good build.</blockquote>"
    "<h2>AmigaDOS</h2><pre>Version\nAvail</pre><script>never show this</script>";
  const char *svg="<svg viewBox='0 0 300 200'><rect width='300' height='200' fill='#15183c'/>"
    "<circle cx='210' cy='81' r='49' fill='#ffbb60'/>"
    "<path fill='#ed656f' d='M161 80 h98 l-2 12 h-94 Z'/>"
    "<path fill='#b74b8b' d='M165 99 h90 l-10 14 h-70 Z'/>"
    "<polygon fill='#894c9f' points='0,130 54,75 106,122 138,97 182,133 263,74 300,110 300,200 0,200'/>"
    "<path fill='#493789' d='M0 143 L100 80 203 159 270 100 300 124 V200 H0 Z'/>"
    "<path fill='#16254d' d='M0 130 L55 103 127 160 195 121 254 154 300 122 V200 H0 Z'/>"
    "<path fill='#2aa8b1' d='M0 161 C100 149 200 174 300 158 V200 H0 Z'/>"
    "<path fill='#185277' d='M0 172 C120 204 245 149 300 179 V200 H0 Z'/>"
    "<g fill='#8ffcf4'><circle cx='30' cy='24' r='2'/><circle cx='72' cy='50' r='1.5'/>"
    "<circle cx='137' cy='35' r='2'/><circle cx='276' cy='27' r='1'/></g></svg>";
  CHECK(mui_item(win,"View","Source preview..."));
  join(path,alpha,"index.html");CHECK(save_text(path,"<h1>Original</h1>",100));
  CHECK(open_file("index.html"));set(source,MUIA_TextEditor_Contents,html);
  set(source,MUIA_TextEditor_HasChanged,TRUE);set(source,MUIA_TextEditor_CursorX,4);
  before=value(source,MUIA_TextEditor_CursorX);action(PV_OPEN);
  CHECK(pv_window && value(pv_window,MUIA_Window_Open) && !pv_image);
  raw=(char *)DoMethod(pv_text,MUIM_TextEditor_ExportText);
  CHECK(raw && strstr(raw,"Workbench build notes") && strstr(raw,"A4000TX & TF4060") && !strstr(raw,"never show"));FreeVec(raw);
  dialog=(struct Window *)value(pv_window,MUIA_Window_Window);CHECK(dialog);
  resize_window(dialog,450,285);CHECK(frame("html"));
  action(PV_CLOSE);
  CHECK(value(source,MUIA_TextEditor_CursorX)==before && value(source,MUIA_TextEditor_HasChanged));
  CHECK(source_contains("<h1>Workbench") && file_has(alpha,"index.html","Original"));
  join(path,alpha,"sunset.svg");CHECK(save_text(path,svg,SOURCE_LIMIT));CHECK(open_file("sunset.svg"));
  action(PV_OPEN);CHECK(pv_image && !pv_image->partial && pv_count>=6);
  dialog=(struct Window *)value(pv_window,MUIA_Window_Window);CHECK(dialog);
  resize_window(dialog,340,280);CHECK(dialog->Width<=340 && dialog->Height<=280);
  CHECK(frame("svg"));
  /* Sky and sun differ even when Workbench maps dark blues to one pen. */
  CHECK(ReadPixel(_rp(pv_canvas),_mleft(pv_canvas)+_mwidth(pv_canvas)/5,_mtop(pv_canvas)+_mheight(pv_canvas)*7/20)!=
        ReadPixel(_rp(pv_canvas),_mleft(pv_canvas)+_mwidth(pv_canvas)*7/10,_mtop(pv_canvas)+_mheight(pv_canvas)*7/20));
  set(source,MUIA_TextEditor_Contents,"<svg><script/></svg>");action(PV_REFRESH);
  CHECK(!pv_image && !pv_count && value(pv_pages,MUIA_Group_ActivePage)==0);
  set(source,MUIA_TextEditor_Contents,svg);action(PV_REFRESH);
  CHECK(pv_image && pv_count>=6);action(PV_CLOSE);CHECK(!pv_image && !pv_count);
  goto finish;
 }
 if(argc==3 && !strcmp(argv[2],"mirror")){
  CHECK(!strcmp(current,alpha));action(LM_OPEN);
  CHECK(lm_window && value(lm_window,MUIA_Window_Open) && value(lm_start,MUIA_Disabled));
  action(LM_START);CHECK(value(lm_window,MUIA_Window_Open));action(LM_CLOSE);
  CHECK(select_path(atask,2));action(LM_OPEN);
  CHECK(value(lm_window,MUIA_Window_Open) && !value(lm_start,MUIA_Disabled));
  CHECK(!strcmp((char *)value(lm_task,MUIA_Text_Contents),"review"));
  CHECK(!strcmp((char *)value(lm_workspace,MUIA_Text_Contents),"alpha"));
  CHECK(strstr(lm_request(LM_START),"start") && strstr(lm_request(LM_REPORT),"report") && strstr(lm_request(LM_STOP),"stop"));
  dialog=(struct Window *)value(lm_window,MUIA_Window_Window);CHECK(dialog);
  resize_window(dialog,340,280);CHECK(dialog->Width<=340 && dialog->Height<=280);
  CHECK(_mbottom(lm_start)<dialog->Height);CHECK(frame("mirror"));
  action(LM_CLOSE);CHECK(!value(win,MUIA_Window_Sleep));
  join(path,atask,".pi-request");CHECK(!exists(path));goto finish;
 }
 if(argc==3 && (!strcmp(argv[2],"group") || !strcmp(argv[2],"batch"))){
  int p,choice;
  CHECK(select_path(atask,2));action(RG_OPEN);
  CHECK(rg_window && value(rg_window,MUIA_Window_Open) && rg_data.count==1);
  CHECK(!strcmp(rg_data.member[0],atask));
  for(p=0;p<rg_projects_count;p++)if(!strcmp(project_paths[rg_project_map[p]],beta))break;
  CHECK(p<rg_projects_count);set(rg_projects,MUIA_List_Active,p);pump();
  for(choice=0;choice<rg_count;choice++)if(!strcmp(rg_choices[choice],btask))break;
  CHECK(choice<rg_count);set(rg_tasks,MUIA_List_Active,choice);action(RG_ADD);action(RG_ADD);
  CHECK(rg_data.count==2 && !strcmp(rg_data.member[1],btask));
  set(rg_port_box,MUIA_String_Contents,"8080");action(RG_SET_PORT);CHECK(rg_data.port[1]==8080);
  set(rg_members,MUIA_List_Active,0);pump();
  set(rg_port_box,MUIA_String_Contents,"8080");action(RG_SET_PORT);CHECK(rg_data.port[0]==0);
  set(rg_port_box,MUIA_String_Contents,"8000");action(RG_SET_PORT);CHECK(rg_data.port[0]==8000);
  set(rg_description,MUIA_TextEditor_Contents,"Keep both builds compatible with the TF4060.\nCheck the process list after updating the display.");
  set(rg_query,MUIA_String_Contents,"task");
  if(!strcmp(argv[2],"batch")){
   cJSON *root,*members,*rows;
   struct TaskFlow *loaded;
   char *text;
   static const char sample[]="["
       "{\"member\":0,\"repo\":\"Demo/Display\",\"kind\":\"pr\",\"number\":31,\"review\":\"Changes requested\",\"ci\":\"Failed\",\"title\":\"Fix palette refresh on resize\"},"
       "{\"member\":0,\"repo\":\"Demo/Display\",\"kind\":\"issue\",\"number\":44,\"title\":\"Preserve the cursor during a screen change\"},"
       "{\"member\":1,\"repo\":\"Demo/Monitor\",\"kind\":\"pr\",\"number\":12,\"ci\":\"Passed\",\"review\":\"Approved\",\"title\":\"Read process priorities in one pass\"},"
       "{\"member\":1,\"repo\":\"Demo/Monitor\",\"kind\":\"issue\",\"number\":16,\"title\":\"Refresh memory totals after a task ends\"}]";
   join(fixture_queue,project_root,".queue-test");
   action(RG_DASH);CHECK(value(dash_window,MUIA_Window_Open) && !dash_count);
   action(RG_BACK);CHECK(!value(rg_window,MUIA_Window_Sleep));
   raw=rg_request(RG_REFRESH,"");CHECK(raw && strstr(raw,"github"));root=cJSON_Parse(raw);free(raw);
   members=cJSON_DetachItemFromObject(cJSON_GetObjectItem(root,"options"),"members");
   cJSON_Delete(root);root=cJSON_CreateObject();rows=cJSON_Parse(sample);CHECK(rows && members);
   cJSON_AddItemToObject(root,"members",members);cJSON_AddItemToObject(root,"rows",rows);
   cJSON_AddStringToObject(root,"utc","2026-12-17 16:30");text=cJSON_PrintUnformatted(root);cJSON_Delete(root);
   join(path,atask,".group-review");CHECK(text && save_text(path,text,65536));free(text);
   action(RG_DASH);CHECK(dash_count==4 && dashboard_member()==0);
   dialog=(struct Window *)value(dash_window,MUIA_Window_Window);CHECK(dialog);
   CHECK(frame("dashboard"));
   resize_window(dialog,340,280);CHECK(dialog->Width<=340 && dialog->Height<=280);
   set(dash_kind,MUIA_Cycle_Active,1);pump();CHECK(dash_count==2);
   set(dash_list,MUIA_List_Active,1);pump();CHECK(dashboard_member()==1);
   set(dash_kind,MUIA_Cycle_Active,3);pump();CHECK(dash_count==1 && dashboard_member()==0);
   action(RG_BACK);CHECK(value(rg_window,MUIA_Window_Open));
   for(i=0;i<picker_count;i++)if(profile_live.items[picker_row[i]].kind==5)break;
   CHECK(i<picker_count);set(profile_picker,MUIA_Cycle_Active,i);pump();
   join(path,btask,".busy");CHECK(save_text(path,"1",8));action(RG_QUEUE);
   CHECK(!task_flow.count && rg_choices);CHECK(DeleteFile((STRPTR)path));
   action(RG_QUEUE);CHECK(task_flow.count==2 && task_flow.paused && !rg_choices);
   loaded=calloc(1,sizeof(*loaded));CHECK(loaded && flow_load(loaded,fixture_queue));
   CHECK(loaded->count==2 && loaded->paused && flow_next(loaded)<0);
   CHECK(file_has(loaded->items[0].path,".repo-group.json",loaded->items[1].path));
   CHECK(file_has(loaded->items[0].path,"main.c","Alpha task"));
   CHECK(file_has(loaded->items[1].path,"main.c","Beta task"));
   CHECK(file_has(loaded->items[1].path,"agent-yolo","0"));
   CHECK(file_has(loaded->items[1].path,"last-prompt.txt","8080) [your task]"));
   CHECK(file_has(loaded->items[0].path,"last-prompt.txt","TF4060"));
   CHECK(file_has(loaded->items[0].path,".queued","Pending"));
   CHECK(file_has(atask,"main.c","Alpha task") && file_has(btask,"main.c","Beta task"));
   free(loaded);flow_event(Q_CLOSE);goto finish;
  }
  raw=rg_request(RG_SEARCH,"task");CHECK(raw);
  join(path,atask,".group-check");CHECK(save_text(path,raw,8192));free(raw);
  set(rg_members,MUIA_List_Active,1);pump();action(RG_SWITCH);
  CHECK(!strcmp(current,btask) && !strcmp(project,beta) && !rg_choices);
  CHECK(file_has(atask,".repo-group.json","TF4060") && file_has(btask,"main.c","Beta task"));
  action(RG_OPEN);CHECK(rg_data.count==2 && rg_data.port[0]==8000 && rg_data.port[1]==8080);
  CHECK(value(rg_members,MUIA_List_Active)==1 && strstr(rg_data.brief,"TF4060"));
  set(rg_query,MUIA_String_Contents,"task");pump();
  dialog=(struct Window *)value(rg_window,MUIA_Window_Window);CHECK(dialog);
  resize_window(dialog,822,444);CHECK(rg_page==-1);
  CHECK(frame("group"));
  resize_window(dialog,340,280);CHECK(dialog->Width<=340 && dialog->Height<=280);
  CHECK(rg_page==RG_MEMBERS && _mwidth(rg_members)>250);
  CHECK(_mbottom(rg_open_button)<dialog->Height && _mbottom(rg_port_box)<dialog->Height);
  CHECK(frame("group-small"));
  rg_show(RG_WORKSPACES);pump();CHECK(_mwidth(rg_projects)>250);action(RG_PICK_TASK);
  CHECK(rg_page==RG_TASKS && _mwidth(rg_tasks)>250);
  rg_show(RG_BRIEF_PAGE);pump();raw=(char *)DoMethod(rg_description,MUIM_TextEditor_ExportText);
  CHECK(raw && strstr(raw,"TF4060"));FreeVec(raw);
  rg_show(RG_REPORTS);pump();CHECK(field_is(rg_query,"task"));
  rg_show(RG_MEMBERS);pump();CHECK(value(rg_members,MUIA_List_Active)==1);
  action(RG_REMOVE);CHECK(rg_data.count==1);action(RG_CANCEL);
  action(RG_OPEN);CHECK(rg_data.count==2);
  set(rg_members,MUIA_List_Active,0);pump();action(RG_GIT);
  CHECK(value(git_window,MUIA_Window_Open) && !strcmp(git_root,atask) && !strcmp(current,atask));action(GT_CLOSE);
  action(RG_OPEN);set(rg_members,MUIA_List_Active,1);pump();action(RG_REMOVE);
  fail_save=1;action(RG_SAVE);CHECK(value(rg_window,MUIA_Window_Open));fail_save=0;
  action(RG_SAVE);action(RG_OPEN);CHECK(rg_data.count==1 && file_has(btask,"main.c","Beta task"));
  join(path,atask,".repo-group.json");CHECK(save_text(path,"changed externally",128));
  action(RG_SAVE);CHECK(value(rg_window,MUIA_Window_Open) && file_has(atask,".repo-group.json","changed externally"));
  action(RG_CANCEL);goto finish;
 }
 if(setup){
  setup_initial();pump();CHECK(setup_window && value(setup_window,MUIA_Window_Open));
  CHECK(value(setup_back,MUIA_Disabled));CHECK(frame("setup"));
  action(SETUP_NEXT);CHECK(setup_step==1 && !value(setup_back,MUIA_Disabled));
  action(SETUP_BACK);CHECK(!setup_step);action(SETUP_CANCEL);
  CHECK(!value(setup_window,MUIA_Window_Open) && !panels.setup);
  /* Later must survive creation of the first last-workspace marker. */
  CHECK(save_text(last,"Work:Unchanged",96));CHECK(panels_save(0));
  panels_startup(last);setup_initial();pump();CHECK(value(setup_window,MUIA_Window_Open));
  set(setup_mode,MUIA_Cycle_Active,1);set(setup_theme,MUIA_Cycle_Active,1);
  action(SETUP_NEXT);action(SETUP_NEXT);CHECK(!value(setup_window,MUIA_Window_Open));
  panels_startup(last);setup_initial();pump();
  CHECK(!value(setup_window,MUIA_Window_Open) && panels.setup && panels.light && panels.left && !panels.right);
  fail_save=1;CHECK(panels_save(0));fail_save=0;
  /* Upgrade from a pre-layout install, then try a future layout schema. */
  CHECK(DeleteFile(fixture_panel));panels_startup(last);setup_initial();
  CHECK(panels.setup && !value(setup_window,MUIA_Window_Open));
  CHECK(save_text(fixture_panel,"2 future layout",96));panels_startup(last);setup_initial();
  CHECK(layout_unrecognized && !panels_save(0) && !value(setup_window,MUIA_Window_Open));
  raw=read_text(fixture_panel,96);CHECK(raw && !strcmp(raw,"2 future layout"));free(raw);
  action(SETUP_OPEN);action(SETUP_NEXT);action(SETUP_NEXT);CHECK(!layout_unrecognized);
  raw=read_text(last,96);CHECK(raw && !strcmp(raw,"Work:Unchanged"));free(raw);
  set(pi_window,MUIA_Window_Open,TRUE);pump();CHECK(value(pi_window,MUIA_Window_Open));
  set(pi_mode,MUIA_Cycle_Active,PI_MODE_CHECKOUT);pump();
  CHECK(value(pi_query,MUIA_Disabled) && value(pi_refresh,MUIA_Disabled) && !value(pi_schedule,MUIA_Disabled));
  CHECK(!strcmp((char *)value(pi_once,MUIA_Text_Contents),"Check now"));
  set(pi_mode,MUIA_Cycle_Active,PI_MODE_LIVE_PYTHON);pump();
  CHECK(value(pi_query,MUIA_Disabled) && value(pi_refresh,MUIA_Disabled) && !value(pi_schedule,MUIA_Disabled));
  CHECK(!value(pi_interval,MUIA_Disabled) && !strcmp((char *)value(pi_once,MUIA_Text_Contents),"Check now"));
  CHECK(frame("pi-live"));
  set(pi_mode,MUIA_Cycle_Active,PI_MODE_CLANG);pump();
  CHECK(!strcmp((char *)value(pi_once,MUIA_Text_Contents),"Look up"));
  CHECK(!value(pi_query,MUIA_Disabled) && value(pi_schedule,MUIA_Disabled) && value(pi_interval,MUIA_Disabled));
  set(pi_mode,MUIA_Cycle_Active,0);pump();
  CHECK(!strcmp((char *)value(pi_once,MUIA_Text_Contents),"Search"));
  CHECK(!value(pi_interval,MUIA_Disabled) && !value(pi_refresh,MUIA_Disabled));
  set(pi_window,MUIA_Window_Open,FALSE);pump();
  /* A ticket belongs to the selected source copy. Drafting must never start a clone or agent. */
  {
   cJSON *proof,*row,*number;char name[32],url[256],*config;const char *repo;
   CHECK(select_path(atask,2));
   join(path,project_root,"review.json");
   raw=read_text(path,8192);
   if(!raw)CHECK(save_text(path,"{\"repository\":\"example/project\",\"branch\":\"termic/test\",\"rows\":[{\"kind\":\"issue\",\"number\":12,\"label\":\"#12 Fix palette\"}]}",8192));
   if(!raw)raw=read_text(path,8192);
   CHECK(raw);proof=cJSON_Parse(raw);CHECK(proof);
   join(path,atask,".host-git-review");CHECK(save_text(path,raw,8192));free(raw);
   repo=gr_field(proof,"repository");row=cJSON_GetArrayItem(cJSON_GetObjectItem(proof,"rows"),0);
   number=cJSON_GetObjectItem(row,"number");CHECK(*repo && cJSON_IsNumber(number));
   snprintf(name,sizeof(name),"Issue %d",number->valueint);
   snprintf(url,sizeof(url),"https://github.com/%s/issues/%d",repo,number->valueint);
   cJSON_DeleteItemFromObject(proof,"rows");config=cJSON_PrintUnformatted(proof);
   join(path,atask,".host-git.json");CHECK(config && save_text(path,config,8192));free(config);
   for(i=0;i<2;i++){
    strcpy(git_root,current);action(GR_OPEN);CHECK(value(git_results,MUIA_List_Entries)==1);
    set(git_results,MUIA_List_Active,0);pump();CHECK(!value(gr_draft,MUIA_Disabled));press(gr_draft);
    CHECK(workspace_draft && value(workspace_form_window,MUIA_Window_Open));
    CHECK(value(workspace_form_mode,MUIA_Disabled) && value(workspace_form_repository,MUIA_Disabled));
    CHECK(!strcmp((char *)value(workspace_form_title,MUIA_String_Contents),name));
    if(!i){action(WF_CLOSE);CHECK(!strcmp(atask,current));}
   }
   set(workspace_form_title,MUIA_String_Contents,"Review import");press(workspace_form_ok);
   CHECK(strstr(current,"/Tasks/review-import") && file_has(current,"main.c","Alpha task"));
   CHECK(file_has(current,"task.txt",url) && file_has(current,".host-git.json",repo));
   CHECK(file_has(current,"agent-yolo","0") && !busy(current));
   join(path,current,".host-git-request");CHECK(!exists(path));cJSON_Delete(proof);
  }
  action(SP_OPEN);CHECK(value(pad_toggle,MUIA_Disabled));
  set(pad_name,MUIA_String_Contents,"Build_notes");action(SP_NEW);
  CHECK(pad_selected>=0 && !value(pad_toggle,MUIA_Disabled));
  set(pad_text,MUIA_TextEditor_Contents,"# TF4060 build notes\n\n- [x] Index the task on the Pi\n- [ ] Build on the Amiga\n\n> Check the Workbench palette first\n\n```c\nULONG colour = 0xffb86c;\n```\n");
  set(pad_text,MUIA_TextEditor_HasChanged,TRUE);
  set(pad_text,MUIA_TextEditor_CursorY,2);set(pad_text,MUIA_TextEditor_CursorX,4);
  press(pad_toggle);CHECK(value(pad_pages,MUIA_Group_ActivePage)==1);
  CHECK(!file_has(current,".scratchpads/Build_notes","TF4060"));
  CHECK(frame("notes"));
  press(pad_toggle);CHECK(!value(pad_pages,MUIA_Group_ActivePage));
  CHECK(value(pad_text,MUIA_TextEditor_CursorX)==4 && value(pad_text,MUIA_TextEditor_CursorY)==2);
  CHECK(value(pad_text,MUIA_TextEditor_HasChanged));action(SP_SAVE);
  CHECK(file_has(current,".scratchpads/Build_notes","# TF4060 build notes"));
  CHECK(file_has(current,".scratchpads/Build_notes","```c"));
  CHECK(!file_has(current,".scratchpads/Build_notes","\033"));
  action(SP_CLOSE);CHECK(!value(pad_window,MUIA_Window_Open));
  goto finish;
 }
 if(light || (argc==3 && !strcmp(argv[2],"editor"))){
  workspace_select(1);pump();
  join(path,current,"render.c");CHECK(save_text(path,"/* Display routines */\n",128));
  join(path,current,"palette.h");CHECK(save_text(path,"#define PEN 17\n",128));
  refresh_files();action(QO_OPEN);
  set(quick_input,MUIA_String_Contents,"rndc");pump();action(QO_ACCEPT);
  CHECK(!strcmp(opened,"render.c"));
  CHECK(open_file("palette.h"));pump();press(tab_button[0]);
  CHECK(!strcmp(opened,"main.c") && tabs->count==3);
  set(source,MUIA_TextEditor_Contents,"int screen_width;\nscr");
  set(source,MUIA_TextEditor_CursorY,1);set(source,MUIA_TextEditor_CursorX,3);
  action(ED_COMPLETE);CHECK(source_contains("\nscreen_width"));
  set(source,MUIA_TextEditor_Contents,"#include <stdio.h>\n#include \"palette.h\"\n\n/* Workbench display test */\nint main(void)\n{\n    int screen_width = 640;\n    printf(\"Display width: %d\\n\", screen_width);\n    return 0;\n}\n");
  colour_pending=1;colour_delay=0;editor_recolour();pump();
  CHECK(source_contains("int screen_width = 640;"));
  set(cli_directory,MUIA_Text_Contents,"Work:Projects/HelloAmiga");
  set(cli_output,MUIA_TextEditor_Contents,"\033P[E6EDF3]Example CLI transcript\n\n> Program\nDisplay width: 640\n");
  set(status,MUIA_Text_Contents,"Editor test. Example source and CLI transcript.");
  if(light){
   CHECK(value(workspace_left,MUIA_HorizWeight)==24 && value(cli_pane,MUIA_VertWeight)==120);
   CHECK(frame("light"));goto finish;
  }
  action(UI_LEFT);CHECK(!value(workspace_left,MUIA_ShowMe) && value(workspace_center,MUIA_ShowMe));
  action(UI_RIGHT);CHECK(!value(workspace_files,MUIA_ShowMe));
  action(UI_RESET);CHECK(value(workspace_files,MUIA_ShowMe) && value(workspace_left,MUIA_ShowMe));
  CHECK(value(workspace_left,MUIA_HorizWeight)==22 && value(cli_pane,MUIA_VertWeight)==100);
  action(SETUP_OPEN);CHECK(setup_window && value(setup_window,MUIA_Window_Open));
  action(SETUP_NEXT);CHECK(setup_step==1);action(SETUP_CANCEL);
  CHECK(frame("editor"));
  action(SETUP_OPEN);
  set(setup_theme,MUIA_Cycle_Active,1);set(setup_mode,MUIA_Cycle_Active,1);
  action(SETUP_NEXT);fail_save=1;action(SETUP_NEXT);fail_save=0;
  CHECK(value(setup_window,MUIA_Window_Open) && !panels.light && panels.right);
  action(SETUP_NEXT);CHECK(!value(setup_window,MUIA_Window_Open));
  CHECK(file_has(project_root,".test-layout","1 1 0 1 1 "));
  panels.right=1;panels.light=0;panels_load();
  CHECK(panels.setup && panels.light && !panels.right && !value(workspace_files,MUIA_ShowMe));
  light_editor=panels.light=0;action(UI_RESET);
  resize_window(window,340,280);
  CHECK(window->Width<=340 && window->Height<=280 && layout_compact);
  action(UI_LEFT);CHECK(value(workspace_left,MUIA_ShowMe));
  action(UI_RIGHT);CHECK(value(workspace_files,MUIA_ShowMe));
  workspace_select(1);pump();CHECK(source_contains("int screen_width = 640;"));
  resize_window(window,1024,700);CHECK(!layout_compact);
  action(PL_OPEN);CHECK(value(prompts_window,MUIA_Window_Open));
  set(prompts_list,MUIA_List_Active,1);pump();CHECK(prompts_selected==1);
  set(prompts_labels,MUIA_String_Contents,"QA");set(prompts_filter,MUIA_String_Contents,"qa");pump();
  CHECK(prompt_visible==1 && prompts_selected==1);
  set(prompts_filter,MUIA_String_Contents,"missing");pump();CHECK(!prompt_visible && prompts_selected==-1);
  set(prompts_filter,MUIA_String_Contents,"");pump();CHECK(prompt_visible==2);
  action(PL_CANCEL);CHECK(!value(prompts_window,MUIA_Window_Open));
  join(path,alpha,"s5-0123456789abcdef.txt");CHECK(save_text(path,"Session fixture",128));
  join(path,alpha,"transcript.txt");CHECK(save_text(path,"Main workspace: build passed.\nPlease review the display routines.",1024));
  action(AT_CHILD);CHECK(workspace_child && value(workspace_form_window,MUIA_Window_Open));
  CHECK(value(workspace_form_repository,MUIA_Disabled) && value(workspace_form_mode,MUIA_Disabled));
  set(workspace_form_title,MUIA_String_Contents,"Review code");
  set(workspace_form_description,MUIA_TextEditor_Contents,"Review only.");
  press(workspace_form_ok);CHECK(strstr(current,"/Tasks/review-code"));
  strcpy(child,current);CHECK(agent_group.count==2 && value(agent_strip,MUIA_ShowMe));
  join(path,child,"s5-0123456789abcdef.txt");CHECK(!exists(path));
  strcpy(jobs[0].path,child);jobs[0].active=1;status_refresh();
  CHECK(strstr((char *)value(agent_tab_buttons[1],MUIA_Text_Contents),"[Running]"));
  jobs[0].active=0;status_refresh();
  CHECK(!strstr((char *)value(agent_tab_buttons[1],MUIA_Text_Contents),"[Running]"));
  CHECK(file_has(child,".agent-parent",".") && file_has(child,"agent-yolo","0"));
  CHECK(file_has(child,"main.c","screen_width") && !any_jobs());
  set(cli_directory,MUIA_Text_Contents,"Work:Projects/HelloAmiga/Tasks/review-code");
  join(path,child,"transcript.txt");CHECK(save_text(path,"Parent review notes in Chat 1.",1024));
  action(CHAT_NEXT);CHECK(chat_slot==2 && chat_read(child)==2);
  join(path,child,".chat2/transcript.txt");CHECK(save_text(path,"Review complete. No changes to the parent source.",1024));
  set(chat_picker,MUIA_Cycle_Active,0);pump();CHECK(chat_slot==1);
  set(chat_picker,MUIA_Cycle_Active,1);pump();CHECK(chat_slot==2);
  CHECK(file_has(child,"transcript.txt","Chat 1."));
  CHECK(frame("child"));
  set(source,MUIA_TextEditor_Contents,"/* Child-only draft */\n");set(source,MUIA_TextEditor_HasChanged,TRUE);
  fail_save=1;action(AT_FIRST);CHECK(!strcmp(current,child) && source_contains("Child-only draft"));
  fail_save=0;action(AT_FIRST);CHECK(!strcmp(current,alpha) && source_contains("screen_width"));
  CHECK(file_has(child,"main.c","Child-only draft"));
  action(AT_FIRST+1);CHECK(!strcmp(current,child));action(AT_DISMISS);
  CHECK(!value(agent_strip,MUIA_ShowMe));action(AT_PARENT);CHECK(!strcmp(current,alpha));
  CHECK(value(agent_strip,MUIA_ShowMe) && agent_group.count==2);
  action(COMPARE_OPEN);CHECK(compare_window && value(compare_window,MUIA_Window_Open));
  for(i=0;i<task_count && strcmp(compare_other,child);i++){set(compare_list,MUIA_List_Active,i);pump();}
  CHECK(!strcmp(compare_other,child));CHECK(frame("compare"));action(COMPARE_USE);
  CHECK(!strcmp(current,child) && file_has(alpha,".agent-winner","Tasks/review-code"));
  CHECK(file_has(alpha,"main.c","screen_width") && file_has(child,"main.c","Child-only draft"));
  goto finish;
 }
 if(argc==3 && !strcmp(argv[2],"menus"))goto menu_checks;
 if(argc==3 && !strcmp(argv[2],"rust")){strcpy(current,alpha);set(source,MUIA_TextEditor_Contents,"/* New workspace */");goto rust_checks;}
 CHECK(strstr((char *)value(heading,MUIA_Text_Contents),"Hello Amiga"));
 CHECK(strstr((char *)value(heading,MUIA_Text_Contents),"Main workspace"));
 CHECK(!strcmp((char *)value(heading,MUIA_ShortHelp),alpha));
 CHECK(row_contains(alpha,0,"< \33bHello Amiga\33n [+]"));
 CHECK(row_contains(atask,2,"      Review changes"));
 CHECK(!row_contains(atask,2,"[Ready]") && !row_contains(alpha,1,"[Ready]"));
 /* Exercise the same state path as a real background worker. Count the
    metadata reads on identical trees, independent of the disk speed. */
 {
  int full,single,selected=value(navigation,MUIA_List_Active);
  fixture_reads=0;navigation_rebuild();full=fixture_reads;
  join(path,atask,"state.txt");CHECK(save_text(path,"Running",32));
  fixture_reads=0;task_row(atask);single=fixture_reads;
  CHECK(single>0 && single<full && row_contains(atask,2,"[Running]"));
  CHECK(value(navigation,MUIA_List_Active)==selected && !strcmp(current,alpha));
  snprintf(report,sizeof(report),"Full tree: %d reads. One task: %d reads.",full,single);
  join(path,project_root,"nav-reads.txt");CHECK(save_text(path,report,sizeof(report)));
  join(path,atask,"state.txt");CHECK(save_text(path,"Archived",32));task_row(atask);
  CHECK(row_index(atask,2)<0);
  CHECK(save_text(path,"Ready",32));task_row(atask);CHECK(row_contains(atask,2,"Review changes"));
 }
 CHECK(disclosure(beta));CHECK(row_contains(beta,0,"> \33bProcess tools\33n [+]"));CHECK(row_index(btask,2)<0);
 CHECK(frame("sidebar"));
 /* Documentation overview uses production rendering and synthetic content.
    Restore the fixture state before continuing the functional flow. */
 workspace_select(1);

 set(source,MUIA_TextEditor_Contents,"/* Hello Amiga: documentation example */\n#include <stdio.h>\n\nint main(void)\n{\n    puts(\"Hello from Termic Amiga!\");\n    return 0;\n}\n");
 set(source,MUIA_TextEditor_HasChanged,FALSE);colour_pending=1;colour_delay=0;editor_recolour();
 set(cli_directory,MUIA_Text_Contents,"Work:Projects/HelloAmiga");
 set(cli_output,MUIA_TextEditor_Contents,"\033P[E6EDF3]Example CLI transcript\n\n> Echo Hello Amiga\nHello Amiga\n\nShell / MicroPython\nOptional Pi Python 3\n");
 set(status,MUIA_Text_Contents,"Documentation example. Synthetic workspaces, source and CLI transcript.");pump();
 CHECK(frame("overview"));
 set(source,MUIA_TextEditor_Contents,"/* Alpha main */\n");set(source,MUIA_TextEditor_HasChanged,FALSE);
 set(cli_output,MUIA_TextEditor_Contents,"");workspace_select(0);pump();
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
 refresh_files();CHECK(open_file("helper.c"));set(source,MUIA_TextEditor_CursorX,4);
 {
  int helper=value(files,MUIA_List_Active),i;
  CHECK(helper>=0 && helper<file_count && !strcmp(file_names[helper],"helper.c"));
  for(i=1;i<file_count;i++)CHECK(file_order(file_names[i-1],file_names[i])<=0);
  refresh_files();CHECK(value(files,MUIA_List_Active)==helper);
  set(source,MUIA_TextEditor_HasChanged,TRUE);fail_save=1;
  CHECK(open_file("helper.c") && value(source,MUIA_TextEditor_CursorX)==4);
  SetAttrs(files,MUIA_NoNotify,TRUE,MUIA_List_Active,MUIV_List_Active_Off,TAG_DONE);
  CHECK(!open_file("main.c") && value(files,MUIA_List_Active)==helper);
  CHECK(value(source,MUIA_TextEditor_HasChanged) && source_contains("Helper source"));
  fail_save=0;set(source,MUIA_TextEditor_HasChanged,FALSE);
 }
 CHECK(tabs->count==2 && tabs->active==1);
 tab_event(TAB_FIRST);CHECK(!strcmp(opened,"main.c"));
 tab_event(TAB_FIRST+1);CHECK(value(source,MUIA_TextEditor_CursorX)==4);
 tab_event(TAB_CLOSE);CHECK(tabs->count==1 && !strcmp(opened,"main.c"));
 quick_event(QO_OPEN);pump();set(quick_input,MUIA_String_Contents,"hlpc");quick_filter();quick_event(QO_ACCEPT);pump();
 CHECK(!strcmp(opened,"helper.c"));set(source,MUIA_TextEditor_CursorX,4);
 CHECK(row_index(atask,2)>=0);
 CHECK(select_path(atask,2));
 CHECK(!strcmp(opened,"main.c"));
 CHECK(select_path(child,2));
 CHECK(!strcmp(opened,"helper.c"));
 CHECK(value(source,MUIA_TextEditor_CursorX)==4 && source_contains("Helper source"));
 i=value(files,MUIA_List_Active);CHECK(i>=0 && i<file_count && !strcmp(file_names[i],"helper.c"));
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
 CHECK(strstr((char *)value(heading,MUIA_Text_Contents),"Amiga tools"));
 CHECK(strstr((char *)value(heading,MUIA_Text_Contents),"Compile utility"));
 CHECK(select_path(atask,2));join(path,child,"helper.c");CHECK(DeleteFile(path));
 CHECK(select_path(child,2) && !strcmp(opened,"main.c") && source_contains("Alpha main"));
 CHECK(!exists(path));
 /* Shared Workspace notes survive task switches without changing task notes. */
 pad_event(SP_OPEN);set(pad_scope,MUIA_Cycle_Active,1);pad_event(SP_SCOPE);pump();
 CHECK(!strcmp(pad_root,alpha));set(pad_name,MUIA_String_Contents,"Shared");pad_event(SP_NEW);pump();
 pad_event(SP_SELECT);CHECK(pad_selected>=0);
 set(pad_text,MUIA_TextEditor_Contents,"Workspace note");set(pad_text,MUIA_TextEditor_HasChanged,TRUE);
 CHECK(pad_save() && file_has(alpha,".scratchpads/Shared","Workspace note"));pad_event(SP_CLOSE);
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
 dispose_input_classes();
 if(workspace_class)__termic_mui_unclass(MUIMasterBase,workspace_class);
 if(board_list_class)__termic_mui_unclass(MUIMasterBase,board_list_class);
 pv_dispose();
 if(action_icon_class)__termic_mui_unclass(MUIMasterBase,action_icon_class);
 if(bodyfont)CloseFont(bodyfont);if(codefont)CloseFont(codefont);
 if(DiskfontBase)CloseLibrary(DiskfontBase);if(GfxBase)CloseLibrary((struct Library *)GfxBase);
 if(IntuitionBase)CloseLibrary((struct Library *)IntuitionBase);if(MUIMasterBase)CloseLibrary(MUIMasterBase);
 snprintf(report,sizeof(report),"%s line=%d closed=1",failed?"FAIL":"PASS",failed);
 join(path,argv[1],"window.result");save_text(path,report,128);return failed?20:0;
}
