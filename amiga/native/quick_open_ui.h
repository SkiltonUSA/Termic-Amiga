/* Quick Open is local. The A314 should never be on the typing path. */

static Object *quick_window,*quick_input,*quick_list;
static char quick_root[PATH_SIZE];
static const struct QuickCommand {const char *name;int action;} quick_commands[]={
    {"Toggle Workspace panel",UI_LEFT},{"Toggle Files and CLI",UI_RIGHT},{"Reset panel sizes",UI_RESET},
    {"Refresh status",UI_METRICS},{"Getting started",SETUP_OPEN},{"Save file",SAVE},{"Build task",BUILD},
    {"Run",RUN},{"Start agent",AGENT},{"Stop job",CANCEL},{"New Workspace",NEWPROJECT},
    {"New task",NEWTASK},{"Focus CLI",FOCUSCOMMAND},
    {"Complete identifier",ED_COMPLETE},{"Editor",PAGE_EDITOR},{"Agent",PAGE_AGENT},{"Build log",PAGE_OUTPUT},
    {"Find definition on Pi",PI_DEFINITION},{"Find references on Pi",PI_REFERENCES},
    {"C definition (clangd)",PI_C_DEFINITION},{"Check Python on Pi",PI_CHECK_PYTHON},
    {"Next conversation",CHAT_NEXT},{"Compare agents",COMPARE_OPEN},
    {"New child agent",AT_CHILD},{"Open parent task",AT_PARENT},
    {"Changes",PAGE_CHANGES},{"Find in workspace",PS_OPEN},{"Git and GitHub",GT_OPEN},{"Repository group",RG_OPEN},{"Live mirror",LM_OPEN},{"Source preview",PV_OPEN},{"Application profiles and sync",AP_OPEN},
    {"Pi / A314",GT_PI},{"Kanban",KB_OPEN},{"Task queue",Q_OPEN},
    {"Scheduled work",SC_OPEN},{"Review edits",CR_OPEN},{"Scratchpads",SP_OPEN},
    {"Prompts",PL_OPEN},{"Process monitor",TM_ACTIVITY_OPEN},{"Keyboard shortcuts",SHORTCUTS},
    {"Agent settings",PF_OPEN},{"Agent access / MCP",AC_OPEN},{"Guide",HELP}
};
#define QUICK_COMMANDS (sizeof(quick_commands)/sizeof(quick_commands[0]))
struct QuickHit {int score,index;};
static struct QuickHit quick_hits[MAX_ITEMS+QUICK_COMMANDS];
static int quick_count;
static void quick_filter(void)
{
    const char *query=(char *)value(quick_input,MUIA_String_Contents);
    int i,j,score,commands=*query=='>';
    if(commands){query++;while(*query==' ')query++;}
    quick_count=0;
    for(i=commands?MAX_ITEMS:0;i<MAX_ITEMS+(int)QUICK_COMMANDS;i++){
        if(i>=file_count && i<MAX_ITEMS)continue;
        score=quick_score(i<MAX_ITEMS?file_names[i]:quick_commands[i-MAX_ITEMS].name,query);
        if(!score)continue;
        j=quick_count++;
        while(j && quick_hits[j-1].score<score){quick_hits[j]=quick_hits[j-1];j--;}
        quick_hits[j].score=score;quick_hits[j].index=i;
    }
    set(quick_list,MUIA_List_Quiet,TRUE);
    DoMethod(quick_list,MUIM_List_Clear);
    for(j=0;j<quick_count;j++){
        char row[200];i=quick_hits[j].index;
        snprintf(row,sizeof(row),"%s%s",i<MAX_ITEMS?"":"> ",i<MAX_ITEMS?file_names[i]:quick_commands[i-MAX_ITEMS].name);
        DoMethod(quick_list,MUIM_List_InsertSingle,row,MUIV_List_Insert_Bottom);
    }
    if(quick_count)set(quick_list,MUIA_List_Active,0);
    set(quick_list,MUIA_List_Quiet,FALSE);
}
static int quick_build(void)
{
    Object *view;
    quick_window=ResponsiveWindowObject,MUIA_Window_ID,MAKE_ID('T','Q','U','I'),
      MUIA_Window_Title,"Termic: Quick Open",MUIA_Window_Width,480,MUIA_Window_Height,260,
      WindowContents,VGroup,Child,elastic_label("Find a file or action. Type > for actions only."),
      Child,quick_input=entry(100),Child,view=list(&quick_list),Child,HGroup,
      Child,button("Open",QO_ACCEPT),Child,button("Cancel",QO_CLOSE),End,End,End;
    if(!quick_window)return 0;
    DoMethod(app,OM_ADDMEMBER,quick_window);
    notify(quick_window,MUIA_Window_CloseRequest,TRUE,QO_CLOSE);
    notify(quick_window,MUIA_Window_InputEvent,(ULONG)"-repeat esc",QO_CLOSE);
    set(view,MUIA_CycleChain,1);
    set(quick_input,MUIA_ShortHelp,"Tab enters the results. Move with the arrow keys. Return opens the selection.");
    notify(quick_input,MUIA_String_Contents,MUIV_EveryTime,QO_FILTER);
    notify(quick_input,MUIA_String_Acknowledge,MUIV_EveryTime,QO_ACCEPT);
    notify(view,MUIA_Listview_DoubleClick,TRUE,QO_ACCEPT);
    return 1;
}
static void quick_event(ULONG id)
{
    int row,i;char *text=NULL,path[PATH_SIZE];
    if(id==QO_OPEN){
        if(!quick_window && !quick_build()){message("Cannot open Quick Open.");return;}
        strcpy(quick_root,current);
        SetAttrs(quick_input,MUIA_NoNotify,TRUE,MUIA_String_Contents,"",TAG_DONE);
        quick_filter();set(quick_window,MUIA_Window_Open,TRUE);
        set(quick_window,MUIA_Window_ActiveObject,quick_input);return;
    }
    if(id==QO_CLOSE){set(quick_window,MUIA_Window_Open,FALSE);return;}
    if(!value(quick_window,MUIA_Window_Open))return;
    if(id==QO_FILTER){quick_filter();return;}
    row=value(quick_list,MUIA_List_Active);
    if(row<0 || row>=quick_count)return;
    i=quick_hits[row].index;
    set(quick_window,MUIA_Window_Open,FALSE);
    if(strcmp(current,quick_root)){message("Task changed. Reopen Quick Open.");return;}
    if(i>=MAX_ITEMS){DoMethod(app,MUIM_Application_ReturnID,quick_commands[i-MAX_ITEMS].action);return;}
    DoMethod(quick_list,MUIM_List_GetEntry,row,&text);
    if(i>=file_count || !text || strcmp(text,file_names[i])){message("File list changed. Reopen Quick Open.");return;}
    join(path,current,file_names[i]);
    if(!exists(path)){refresh_files();message("File removed. Refreshed the list.");return;}
    if(open_file(file_names[i])){workspace_select(1);set(win,MUIA_Window_ActiveObject,source);}
}
