enum { UI_NAVIGATION=5,UI_FILES,UI_CLI,UI_PROCESSORS };
enum { UI_LAYOUT=6101,UI_VIEW,UI_PAGE,UI_LEFT,UI_RIGHT,UI_RESET,UI_METRICS,
       SETUP_OPEN,SETUP_BACK,SETUP_NEXT,SETUP_CANCEL };
static void panels_measure(void);
static void panels_apply(void);
static void setup_event(int id);
static void status_refresh(void);
static Object *workspace_body,*workspace_row,*workspace_view,*workspace_left,*workspace_files;
static Object *project_pane,*task_pane,*file_pane,*cli_pane,*workspace_center,*task_actions,*project_actions;
static Object *workspace_balance_a,*workspace_balance_b,*files_balance;
static Object *tab_caption[5],*workspace_tabs,*workspace_extra,*workspace_small_actions;
static Object *agent_compose,*profile_actions,*profile_buttons,*activity_caption,*instruction_caption;
static int layout_compact=-1,layout_view=-1;
static const char *workspace_views[]={"Agent","Editor","Build log","Changes","Settings",
    "Workspace","Files","CLI","Processors",NULL};
static struct MUI_CustomClass *workspace_class;
struct WorkspaceData {struct MUI_EventHandlerNode events;};
static ULONG workspace_dispatch(__reg("a0") struct IClass *cl,__reg("a2") Object *obj,__reg("a1") Msg msg)
{
    struct WorkspaceData *data=obj?INST_DATA(cl,obj):NULL;
    switch(msg->MethodID) {
    case MUIM_Setup:
        if(!DoSuperMethodA(cl,obj,msg))return FALSE;
        memset(data,0,sizeof(*data));data->events.ehn_Object=obj;data->events.ehn_Class=cl;
        data->events.ehn_Events=IDCMP_NEWSIZE|IDCMP_RAWKEY;
        DoMethod(_win(obj),MUIM_Window_AddEventHandler,&data->events);return TRUE;
    case MUIM_Cleanup:DoMethod(_win(obj),MUIM_Window_RemEventHandler,&data->events);break;
    case MUIM_HandleEvent:
        {
            struct IntuiMessage *im=((struct MUIP_HandleEvent *)msg)->imsg;
            if(im && im->Class==IDCMP_NEWSIZE)DoMethod(app,MUIM_Application_ReturnID,UI_LAYOUT);
            else if(im && termic_key_event(im))return MUI_EventHandlerRC_Eat;
            return 0;
        }
    }
    return DoSuperMethodA(cl,obj,msg);
}
static int center_view(int view)
{
    return view<5 || view==UI_PROCESSORS;
}
static void workspace_page(int view)
{
    termic_monitor_visible(view==UI_PROCESSORS);
    if(center_view(view))
        SetAttrs(pages,MUIA_NoNotify,TRUE,MUIA_Group_ActivePage,view==UI_PROCESSORS?5:view,TAG_DONE);
}
static void workspace_layout(void)
{
    struct Window *w=(struct Window *)value(win,MUIA_Window_Window);
    static const char *short_names[]={"Edit","Log","Git","Prefs","CPU"};
    int view,compact,i;
    if(!workspace_body || !w)return;
    view=value(workspace_view,MUIA_Cycle_Active);
    compact=w->Width<800 || w->Height<500;
    if(view==layout_view && compact==layout_compact)return;
    if(compact && layout_compact==0)panels_measure();
    /* Switching work tabs leaves the surrounding panes in place. Avoid
     * renegotiating every splitter and editor just to change pages. */
    if(compact==layout_compact && (!compact || (center_view(view) && center_view(layout_view)))) {
        layout_view=view;
        workspace_page(view);
        return;
    }
    /* Keep the same widgets, buffers, cursor and selection when changing
     * layouts. Nothing is rebuilt or saved as a consequence of a resize. */
    DoMethod(workspace_body,MUIM_Group_InitChange);
    if(compact!=layout_compact){
        for(i=0;i<5;i++){
            const char *full=workspace_views[i==4?UI_PROCESSORS:i+1];
            SetAttrs(tab_caption[i],MUIA_Text_Contents,compact?short_names[i]:full,MUIA_ShortHelp,full,TAG_DONE);
        }
    }
    set(workspace_view,MUIA_ShowMe,compact);
    set(workspace_extra,MUIA_ShowMe,!compact);
    set(workspace_small_actions,MUIA_ShowMe,compact);
    set(activity_caption,MUIA_ShowMe,!compact);
    set(instruction_caption,MUIA_ShowMe,!compact);
    set(workspace_balance_a,MUIA_ShowMe,!compact && panels.left);
    set(workspace_balance_b,MUIA_ShowMe,!compact && panels.right);
    set(files_balance,MUIA_ShowMe,!compact && panels.right);
    set(metrics,MUIA_ShowMe,!compact);
    navigation_visible=compact?view==UI_NAVIGATION:panels.left;
    set(workspace_left,MUIA_ShowMe,navigation_visible);
    set(project_pane,MUIA_ShowMe,!compact || view==UI_NAVIGATION);
    set(workspace_files,MUIA_ShowMe,compact?(view==UI_FILES || view==UI_CLI):panels.right);
    set(file_pane,MUIA_ShowMe,!compact || view==UI_FILES);
    set(cli_pane,MUIA_ShowMe,!compact || view==UI_CLI);
    set(workspace_center,MUIA_ShowMe,!compact || center_view(view));
    workspace_page(view);
    DoMethod(workspace_body,MUIM_Group_ExitChange);
    layout_view=view;layout_compact=compact;
}
static void workspace_select(int view)
{
    if(!workspace_view)return;
    SetAttrs(workspace_view,MUIA_NoNotify,TRUE,MUIA_Cycle_Active,view,TAG_DONE);
    workspace_layout();
}
static int workspace_event(ULONG id)
{
    if(id>=SETUP_OPEN && id<=SETUP_CANCEL){setup_event(id);return 1;}
    if(id==UI_METRICS){status_refresh();return 1;}
    if(id==UI_LEFT || id==UI_RIGHT || id==UI_RESET){
        if(layout_compact && id!=UI_RESET){workspace_select(id==UI_LEFT?UI_NAVIGATION:UI_FILES);return 1;}
        panels_measure();
        if(id==UI_RESET){
            struct PanelPrefs defaults=PANEL_DEFAULTS;
            defaults.light=panels.light;defaults.setup=panels.setup;panels=defaults;
            set(workspace_left,MUIA_HorizWeight,22);set(workspace_center,MUIA_HorizWeight,65);
            set(workspace_files,MUIA_HorizWeight,23);set(file_pane,MUIA_VertWeight,100);set(cli_pane,MUIA_VertWeight,100);
        }else if(id==UI_LEFT)panels.left=!panels.left;
        else panels.right=!panels.right;
        panels_apply();return 1;
    }
    if(id==UI_PAGE){int page=value(pages,MUIA_Group_ActivePage);workspace_select(page==5?UI_PROCESSORS:page);return 1;}
    if(id==UI_VIEW || id==UI_LAYOUT){workspace_layout();return 1;}
    return 0;
}
