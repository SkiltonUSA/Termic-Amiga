/* Store only Termic settings. Never rewrite Workbench or global MUI prefs. */
#ifndef PANEL_FILE
#define PANEL_FILE APP_FILE(layout,"layout.txt")
#endif
static Object *setup_window,*setup_mode,*setup_theme,*setup_note,*setup_page,*setup_next;
static int setup_step,layout_unrecognized;
static char saved_layout[96];
static Object *setup_back;
static const char *setup_modes[]={"Both side panels","Workspace only","Files and CLI only","Editor focus",NULL};
static const char *setup_themes[]={"Dark","Light",NULL};
static void panels_load(void)
{
    char *text=read_text(PANEL_FILE,96);
    struct PanelPrefs defaults=PANEL_DEFAULTS;
    panels=defaults;
    saved_layout[0]=0;
    if(panel_parse(&panels,text))panel_format(saved_layout,&panels);
    /* A newer version may know what these bytes mean. Leave them alone on quit. */
    layout_unrecognized=!*saved_layout && (text || exists(PANEL_FILE));
    free(text);light_editor=panels.light;
}
static void panels_startup(const char *last_workspace)
{
    panels_load();
    if(!*saved_layout && !layout_unrecognized && exists(last_workspace))panels.setup=1;
}
static void panels_measure(void)
{
    unsigned a,b,c;
    if(layout_compact!=0)return;
    if(panels.left && panels.right){
        a=value(workspace_left,MUIA_HorizWeight);b=value(workspace_center,MUIA_HorizWeight);
        c=value(workspace_files,MUIA_HorizWeight);
        if(a && b && c){panels.nav=a;panels.center=b;panels.files=c;}
    }
    if(panels.right){
        a=value(file_pane,MUIA_VertWeight);b=value(cli_pane,MUIA_VertWeight);
        if(a && b){panels.upper=a;panels.lower=b;}
    }
}
static int panels_save(int explicit_save)
{
    char text[96];
    panel_format(text,&panels);
    if(layout_unrecognized && !explicit_save)return 0;
    if(!strcmp(text,saved_layout))return 1;
    if(!save_text(PANEL_FILE,text,96))return 0;
    strcpy(saved_layout,text);layout_unrecognized=0;
    return 1;
}
static void panels_apply(void)
{
    layout_compact=-1;workspace_layout();
}
static void setup_show_step(void)
{
    set(setup_back,MUIA_Disabled,!setup_step);
    set(setup_page,MUIA_Group_ActivePage,setup_step);
    set(setup_next,MUIA_Text_Contents,setup_step?"Finish":"Next");
}
static void setup_event(int id)
{
    if(id==SETUP_OPEN){
        if(!setup_window){
            setup_window=ResponsiveWindowObject,MUIA_Window_Title,"Termic: Getting started",
            MUIA_Window_ID,MAKE_ID('T','S','T','P'),MUIA_Window_Width,490,MUIA_Window_Height,235,
            WindowContents,VGroup,
            Child,setup_page=VGroup,MUIA_Group_PageMode,TRUE,
            Child,VGroup,Child,label("\33b1. Choose your layout"),Child,setup_mode=cycle(setup_modes),
            Child,label("Editor and console colours (next launch)"),Child,setup_theme=cycle(setup_themes),End,
            Child,VGroup,Child,label("\33b2. Choose how to start"),
            Child,label("Tiny works offline. Select agents in Settings.\nFor Codex or Claude, start the AI Proxy.\nUse Tools > Pi / A314 jobs to check the Pi."),
            Child,HGroup,Child,button("Agents...",PF_OPEN),Child,button("Pi jobs...",GT_PI),End,End,End,
            Child,setup_note=elastic_label("Use Right Amiga / to find files and actions."),
            Child,HGroup,Child,setup_back=button("Back",SETUP_BACK),Child,setup_next=button("Next",SETUP_NEXT),
            Child,button("Later",SETUP_CANCEL),End,End,End;
            if(!setup_window)return;
            DoMethod(app,OM_ADDMEMBER,setup_window);
            notify(setup_window,MUIA_Window_CloseRequest,TRUE,SETUP_CANCEL);
            notify(setup_window,MUIA_Window_InputEvent,(ULONG)"-repeat esc",SETUP_CANCEL);
        }
        set(setup_mode,MUIA_Cycle_Active,!panels.left*2+!panels.right);
        set(setup_theme,MUIA_Cycle_Active,panels.light);
        set(setup_note,MUIA_Text_Contents,layout_unrecognized?
            "Finish replaces unreadable layout settings. Later keeps them.":
            "Use Right Amiga / to find files and actions.");
        setup_step=0;setup_show_step();set(setup_window,MUIA_Window_Open,TRUE);return;
    }
    if(id==SETUP_BACK){setup_step=0;setup_show_step();return;}
    if(id==SETUP_NEXT && !setup_step){setup_step=1;setup_show_step();return;}
    if(id==SETUP_NEXT){
        int mode=value(setup_mode,MUIA_Cycle_Active);
        struct PanelPrefs saved;
        panels_measure();saved=panels;
        panels.left=!(mode&2);panels.right=!(mode&1);panels.light=value(setup_theme,MUIA_Cycle_Active);
        panels.setup=1;
        if(!panels_save(1)){
            panels=saved;set(setup_note,MUIA_Text_Contents,"Save failed. Check Program/Config.");return;
        }
        panels_apply();message("Layout saved. Colour changes apply when Termic reopens.");
    }
    set(setup_window,MUIA_Window_Open,FALSE);
}
static void setup_initial(void)
{
    if(layout_unrecognized)message("Unknown layout. Open Getting started to replace it.");
    else if(!panels.setup)setup_event(SETUP_OPEN);
}
/* Draw on selection, explicit refresh and job transitions. Never poll a
 * mounted Pi volume, iterate Exec task lists or probe the network here. */
#include <exec/execbase.h>
static void status_refresh(void)
{
    UWORD flags=(*(struct ExecBase **)4)->AttnFlags;
    const char *cpu=flags&AFF_68060?"68060":flags&AFF_68040?"68040":flags&AFF_68030?"68030":
        flags&AFF_68020?"68020":flags&AFF_68010?"68010":"68000";
    static char details[384];
    char leaf[PATH_SIZE],*last=NULL;
    int i,running=0,here=0,proxy;
    if(!metrics)return;
    if(agent_group.count>1)agent_tabs_render(NULL);
    for(i=0;i<16;i++)if(jobs[i].active){running++;if(!strcmp(jobs[i].path,current))here=1;}
    if(*current && chat_file(leaf,sizeof(leaf),current,chat_slot,".last-usage"))last=read_text(leaf,127);
    if(last)last[strcspn(last,"\033\r\n")]=0;
    proxy=relay_capacity_file(TERMIC_RELAY_ROOT "/host.json") || relay_capacity_file(TERMIC_RELAY_ROOT "/host.prev");
    snprintf(details,sizeof(details),"%s  %luM free  |  %s  |  %s %d  |  %s",
        cpu,(unsigned long)AvailMem(MEMF_FAST)/1048576UL,proxy?"Proxy ready":"No proxy signal",
        here?"Running":"Jobs",running,last?last:"Usage n/a");
    SetAttrs(metrics,MUIA_Text_Contents,details,MUIA_ShortHelp,details,TAG_DONE);
    free(last);
}
