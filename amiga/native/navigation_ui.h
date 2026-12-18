/* One native MUI list, with project disclosure rows and indented workspaces.
 * Row storage is proportional to visible children, not projects * task limit.
 * Disclosure changes presentation only: never save or reload editor buffers. */
#include "navigation_state.h"
static Object *navigation_filter,**navigation_menus;
static const char *navigation_filters[]={"Active","Hidden","Archived","All","Trash",NULL};
static void navigation_rebuild(void);
static int navigation_flag(const char *folder,const char *file)
{
    char path[PATH_SIZE],*raw;int flag;
    if(!folder || !*folder)return 0;
    join(path,folder,file);raw=read_value(path,16);flag=raw && !strcmp(raw,"1");free(raw);return flag;
}
static int navigation_hidden(const char *path,int project_scope)
{return navigation_flag(path,project_scope?".hide-project":".hide-task");}
static int navigation_deleted(const char *path,int project_scope)
{return navigation_flag(path,project_scope?".trash-project":".trash-task");}
static int navigation_archived(const char *folder,int project_scope)
{
    char path[PATH_SIZE],*state;int archived;
    if(project_scope)return navigation_flag(folder,".archive-project");
    if(!folder || !*folder)return 0;
    join(path,folder,"state.txt");state=read_value(path,32);
    archived=state && !strcmp(state,"Archived");free(state);return archived;
}
static void navigation_menu_titles(void)
{
    if(!navigation_menus)return;
    set(navigation_menus[NAV_HIDE_PROJECT],MUIA_Menuitem_Title,navigation_hidden(project,1)?"Show Workspace":"Hide Workspace");
    set(navigation_menus[NAV_HIDE_TASK],MUIA_Menuitem_Title,navigation_hidden(current,0)?"Show task":"Hide task");
    set(navigation_menus[NAV_ARCHIVE_PROJECT],MUIA_Menuitem_Title,navigation_archived(project,1)?"Restore Workspace":"Archive Workspace");
    set(navigation_menus[NAV_ARCHIVE_TASK],MUIA_Menuitem_Title,navigation_archived(current,0)?"Restore task":"Archive task");
    set(navigation_menus[NAV_DELETE_PROJECT],MUIA_Menuitem_Title,navigation_deleted(project,1)?"Restore Workspace from Trash":"Delete Workspace...");
    set(navigation_menus[NAV_DELETE_TASK],MUIA_Menuitem_Title,navigation_deleted(current,0)?"Restore task from Trash":"Delete task...");
}
struct NavigationRow {
    struct NavigationRow *next;
    int project_index, kind; /* 0 project, 1 main workspace, 2 task */
    char path[PATH_SIZE];
};
static Object *navigation_caption(const char *text)
{
    return TextObject,MUIA_Font,bodyfont?(ULONG)bodyfont:MUIV_Font_Normal,
        MUIA_FixWidthTxt,"Project",MUIA_Text_Contents,text,End;
}
static struct NavigationRow *navigation_rows,*navigation_tail;
static char navigation_expanded[MAX_ITEMS][PATH_SIZE],navigation_pending[PATH_SIZE],navigation_add_parent[PATH_SIZE];
static int navigation_expanded_count,navigation_pending_open,navigation_visible=1;
static struct NavigationRow *navigation_row(int index)
{
    struct NavigationRow *row=navigation_rows;
    if(index<0)return NULL;
    while(row && index--)row=row->next;
    return row;
}
static int navigation_is_expanded(const char *path)
{
    int i;for(i=0;i<navigation_expanded_count;i++)
        if(!strcmp(path,navigation_expanded[i]))return 1;
    return 0;
}
static void navigation_expand(const char *path,int expand)
{
    int i;
    for(i=0;i<navigation_expanded_count;i++)if(!strcmp(path,navigation_expanded[i]))break;
    if(expand && i==navigation_expanded_count && i<MAX_ITEMS)
        strcpy(navigation_expanded[navigation_expanded_count++],path);
    else if(!expand && i<navigation_expanded_count) {
        navigation_expanded_count--;
        memmove(navigation_expanded+i,navigation_expanded+i+1,
                (navigation_expanded_count-i)*PATH_SIZE);
    }
}
static void navigation_clear(void)
{
    struct NavigationRow *row;
    while((row=navigation_rows)!=NULL){navigation_rows=row->next;free(row);}
    navigation_tail=NULL;
}
static void navigation_label(struct NavigationRow *row,char *labeltext,unsigned size)
{
    char path[PATH_SIZE],*name,*state;
    const char *suffix=navigation_deleted(row->path,!row->kind)?" [Trash]":navigation_hidden(row->path,!row->kind)?" [Hidden]":(!row->kind && navigation_archived(row->path,1))?" [Archived]":"";
    if(!row->kind) {
        join(path,row->path,"name.txt");name=read_value(path,120);
        snprintf(labeltext,size,"%s \33b%s\33n [+]%s",navigation_is_expanded(row->path)?"<":">",
                 name && *name?name:FilePart(row->path),suffix);free(name);
    } else if(row->kind==1) {
        join(path,row->path,"state.txt");state=read_value(path,32);
        if(state && *state && strcmp(state,"Ready"))
            snprintf(labeltext,size,"      Main workspace [%s]%s",state,suffix);
        else snprintf(labeltext,size,"      Main workspace%s",suffix);
        free(state);
    } else {
        char task[180];task_label(row->path,1,task,sizeof(task));
        snprintf(labeltext,size,"      %s%s",task,suffix);
    }
}
static int navigation_add(const char *path,int parent,int kind)
{
    struct NavigationRow *row=calloc(1,sizeof(*row));char labeltext[200];
    LONG before;
    if(!row)return 0;
    row->project_index=parent;row->kind=kind;strcpy(row->path,path);
    navigation_label(row,labeltext,sizeof(labeltext));
    before=value(navigation,MUIA_List_Entries);
    DoMethod(navigation,MUIM_List_InsertSingle,labeltext,MUIV_List_Insert_Bottom);
    if(value(navigation,MUIA_List_Entries)!=before+1){free(row);return 0;}
    if(navigation_tail)navigation_tail->next=row;else navigation_rows=row;
    navigation_tail=row;return 1;
}
static void navigation_select_current(void)
{
    struct NavigationRow *row;int i=0,selected=-1,parent=-1;
    navigation_menu_titles();
    if(!navigation)return;
    for(row=navigation_rows;row;row=row->next,i++) {
        if(!row->kind && !strcmp(row->path,project))parent=i;
        if(row->kind && !strcmp(row->path,current))selected=i;
    }
    SetAttrs(navigation,MUIA_NoNotify,TRUE,MUIA_List_Active,selected<0?parent:selected,TAG_DONE);
}
static int navigation_child_matches(const char *path,int filter,int ph,int pa,int pd)
{
    return navigation_matches(filter,ph || navigation_hidden(path,0),
        pa || navigation_archived(path,0),pd || navigation_deleted(path,0));
}
static void navigation_rebuild(void)
{
    char (*paths)[PATH_SIZE],base[PATH_SIZE];int i,j,count,ok=1,filter,ph,pa,pd,show;
    unsigned char matched[MAX_ITEMS];LONG first;
    if(!navigation)return;
    filter=navigation_filter?value(navigation_filter,MUIA_Cycle_Active):NAV_ACTIVE;
    paths=malloc(MAX_ITEMS*PATH_SIZE);
    if(!paths){message("Not enough memory to refresh Workspaces and tasks.");return;}
    first=value(navigation,MUIA_List_First);
    DoMethod(navigation,MUIM_KillNotify,MUIA_List_Active);
    set(navigation,MUIA_List_Quiet,TRUE);
    DoMethod(navigation,MUIM_List_Clear);navigation_clear();
    for(i=0;i<project_count && ok;i++) {
        ph=navigation_hidden(project_paths[i],1);pa=navigation_archived(project_paths[i],1);pd=navigation_deleted(project_paths[i],1);
        if((pd && filter!=NAV_TRASH) || (filter==NAV_ACTIVE && (ph || pa)))continue;
        show=navigation_matches(filter,ph,pa,pd);
        count=0;
        /* Filtered children keep their project heading as navigable context. */
        if(!show || navigation_is_expanded(project_paths[i])) {
            join(base,project_paths[i],"Tasks");scan_drawers(base,paths,&count);
            for(j=0;j<count;j++){matched[j]=navigation_child_matches(paths[j],filter,ph,pa,pd);if(matched[j])show=1;}
            if(navigation_child_matches(project_paths[i],filter,ph,pa,pd))show=1;
        }
        if(!show)continue;
        ok=navigation_add(project_paths[i],i,0);
        if(!ok || !navigation_is_expanded(project_paths[i]))continue;
        if(navigation_child_matches(project_paths[i],filter,ph,pa,pd))ok=navigation_add(project_paths[i],i,1);
        for(j=0;j<count && ok;j++)if(matched[j])ok=navigation_add(paths[j],i,2);
    }
    free(paths);navigation_select_current();
    set(navigation,MUIA_List_First,first);
    set(navigation,MUIA_List_Quiet,FALSE);
    notify(navigation,MUIA_List_Active,MUIV_EveryTime,NAV_SELECT);
    if(!ok)message("Not enough memory to display every task. Existing work is unchanged.");
}
/* Only task state changes take this path. Visibility/rename operations
 * rebuild the tree separately. The usual Running -> Review transition needs
 * one label, even when many other Workspaces are expanded. */
static void navigation_update(const char *path)
{
    struct NavigationRow *row;
    char labeltext[200],*previous=NULL;
    int i=0,filter;
    LONG selected,first,count;
    if(!navigation)return;
    filter=navigation_filter?value(navigation_filter,MUIA_Cycle_Active):NAV_ACTIVE;
    for(row=navigation_rows;row;row=row->next,i++)
        if(row->kind && !strcmp(row->path,path))break;
    if(!row || (filter!=NAV_ACTIVE && filter!=NAV_ALL) ||
       (filter==NAV_ACTIVE && navigation_archived(path,0))) {
        /* A restored task can enter the filter, or an archived one leave. */
        navigation_rebuild();
        return;
    }
    if(filter==NAV_ALL && !strcmp(path,current))navigation_menu_titles();
    navigation_label(row,labeltext,sizeof(labeltext));
    DoMethod(navigation,MUIM_List_GetEntry,i,&previous);
    if(previous && !strcmp(previous,labeltext))return;
    selected=value(navigation,MUIA_List_Active);
    first=value(navigation,MUIA_List_First);
    count=value(navigation,MUIA_List_Entries);
    DoMethod(navigation,MUIM_KillNotify,MUIA_List_Active);
    set(navigation,MUIA_List_Quiet,TRUE);
    /* Insert first. If MUI runs out of memory the old row still matches
     * the path table, so a click cannot open the wrong task. */
    DoMethod(navigation,MUIM_List_InsertSingle,labeltext,i);
    if(value(navigation,MUIA_List_Entries)==count+1)
        DoMethod(navigation,MUIM_List_Remove,i+1);
    SetAttrs(navigation,MUIA_NoNotify,TRUE,MUIA_List_Active,selected,
             MUIA_List_First,first,MUIA_List_Quiet,FALSE,TAG_DONE);
    notify(navigation,MUIA_List_Active,MUIV_EveryTime,NAV_SELECT);
}
static void navigation_toggle_pending(void)
{
    if(!*navigation_pending)return;
    if(navigation_is_expanded(navigation_pending)==navigation_pending_open) {
        *navigation_pending=0;
        return;
    }
    navigation_expand(navigation_pending,navigation_pending_open);
    *navigation_pending=0;navigation_rebuild();
}
/* The add control follows the actual title width, including MUI's font and
 * horizontal scrolling. Match List_TestPos's column-relative coordinate. */
static int navigation_add_offset(struct NavigationRow *row)
{
    char path[PATH_SIZE],*name;struct RastPort rp;int width;
    InitRastPort(&rp);SetFont(&rp,_font(navigation));
    join(path,row->path,"name.txt");name=read_value(path,120);
    SetSoftStyle(&rp,0,FSF_BOLD|FSF_ITALIC|FSF_UNDERLINED);
    width=TextLength(&rp,"> ",2)+TextLength(&rp," ",1);
    SetSoftStyle(&rp,FSF_BOLD,FSF_BOLD|FSF_ITALIC|FSF_UNDERLINED);
    width+=TextLength(&rp,name && *name?name:FilePart(row->path),strlen(name && *name?name:FilePart(row->path)));
    free(name);return width;
}
static ULONG navigation_pointer(struct IntuiMessage *im)
{
    struct NavigationRow *row=NULL;struct MUI_List_TestPos_Result hit;
    Object *active;int expand=-1;
    if(!navigation || !navigation_view || !navigation_visible)return 0;
    if(im->Class==IDCMP_MOUSEBUTTONS && im->Code==SELECTDOWN) {
        if(im->MouseX<_mleft(navigation) || im->MouseX>_mright(navigation) ||
           im->MouseY<_mtop(navigation) || im->MouseY>_mbottom(navigation))return 0;
        memset(&hit,0,sizeof(hit));hit.entry=-1;
        DoMethod(navigation,MUIM_List_TestPos,im->MouseX,im->MouseY,&hit);
        row=navigation_row(hit.entry);if(!row || row->kind)return 0;
        {
            struct RastPort rp;int arrow,start,add;
            InitRastPort(&rp);SetFont(&rp,_font(navigation));
            arrow=TextLength(&rp,"> ",2);
            if(hit.xoffset<0)return 0;
            if(hit.xoffset>=arrow) {
                start=navigation_add_offset(row);add=TextLength(&rp,"[+]",3);
                if(hit.xoffset<start || hit.xoffset>=start+add)return 0;
                strcpy(navigation_add_parent,row->path);
                DoMethod(app,MUIM_Application_ReturnID,WF_ROW_ADD);return 1;
            }
        }
    } else if(im->Class==IDCMP_RAWKEY && (im->Code==0x4e || im->Code==0x4f)) {
        active=(Object *)value(win,MUIA_Window_ActiveObject);
        if(active!=navigation && active!=navigation_view)return 0;
        row=navigation_row(value(navigation,MUIA_List_Active));if(!row)return 0;
        expand=im->Code==0x4e;
    } else return 0;
    if(!*navigation_pending) {
        strcpy(navigation_pending,project_paths[row->project_index]);
        navigation_pending_open=expand<0?!navigation_is_expanded(navigation_pending):expand;
        DoMethod(app,MUIM_Application_ReturnID,NAV_TOGGLE);
    }
    set(win,MUIA_Window_ActiveObject,navigation_view);
    return 1;
}

/* Register on the focusable listview, so disclosure is handled before its
 * ordinary selection handler. A window-level handler can be preempted by it. */
static struct MUI_CustomClass *navigation_class;
struct NavigationData {struct MUI_EventHandlerNode events;};
static ULONG navigation_dispatch(__reg("a0") struct IClass *cl,
                                 __reg("a2") Object *obj,__reg("a1") Msg msg)
{
    struct NavigationData *data=obj?INST_DATA(cl,obj):NULL;
    switch(msg->MethodID) {
    case MUIM_Setup:
        if(!DoSuperMethodA(cl,obj,msg))return FALSE;
        memset(data,0,sizeof(*data));data->events.ehn_Object=obj;data->events.ehn_Class=cl;
        data->events.ehn_Priority=20;data->events.ehn_Events=IDCMP_MOUSEBUTTONS|IDCMP_RAWKEY;
        DoMethod(_win(obj),MUIM_Window_AddEventHandler,&data->events);return TRUE;
    case MUIM_Cleanup:
        DoMethod(_win(obj),MUIM_Window_RemEventHandler,&data->events);break;
    case MUIM_HandleEvent:
        if(((struct MUIP_HandleEvent *)msg)->imsg && navigation_pointer(((struct MUIP_HandleEvent *)msg)->imsg))
            return MUI_EventHandlerRC_Eat;
        return 0;
    }
    return DoSuperMethodA(cl,obj,msg);
}
static Object *navigation_list(void)
{
    if(!navigation_class)navigation_class=__termic_mui_class(MUIMasterBase,NULL,MUIC_Listview,NULL,
        sizeof(struct NavigationData),(APTR)navigation_dispatch);
    if(!navigation_class)return NULL;
    return NewObject(navigation_class->mcc_Class,NULL,MUIA_CycleChain,1,MUIA_Listview_List,
        navigation=ListObject,InputListFrame,MUIA_Font,bodyfont?(ULONG)bodyfont:MUIV_Font_List,
        MUIA_List_ConstructHook,MUIV_List_ConstructHook_String,
        MUIA_List_DestructHook,MUIV_List_DestructHook_String,End,TAG_DONE);
}
static void navigation_free_class(void)
{
    if(navigation_class){__termic_mui_unclass(MUIMasterBase,navigation_class);navigation_class=NULL;}
}

static int navigation_queue_reserved(const char *path);
static int navigation_task_reserved(const char *path)
{
    int i;
    if(busy(path) || worker_registered(path) || navigation_queue_reserved(path))return 1;
    for(i=0;i<CLI_UI_SESSIONS;i++)
        if(cli_views[i].session.port && !cli_views[i].session.exited &&
           !strcmp(cli_views[i].session.directory,path))return 1;
    return 0;
}
/* Do not use the visible 128-task cap when checking a whole project. */
static int navigation_reserved(const char *path,int project_scope)
{
    char base[PATH_SIZE],child[PATH_SIZE];BPTR lock;struct FileInfoBlock *fib;int reserved=0;
    if(navigation_task_reserved(path))return 1;
    if(!project_scope)return 0;
    join(base,path,"Tasks");lock=Lock((STRPTR)base,ACCESS_READ);
    if(!lock)return IoErr()!=ERROR_OBJECT_NOT_FOUND;
    fib=AllocDosObject(DOS_FIB,NULL);
    if(!fib || !Examine(lock,fib))reserved=1;
    else {
        while(ExNext(lock,fib)) {
            if(fib->fib_DirEntryType!=ST_USERDIR || fib->fib_FileName[0]=='.')continue;
            if(strlen(base)+strlen(fib->fib_FileName)+2>=sizeof(child)){reserved=1;break;}
            join(child,base,fib->fib_FileName);
            if(navigation_task_reserved(child)){reserved=1;break;}
        }
        if(!reserved && IoErr()!=ERROR_NO_MORE_ENTRIES)reserved=1;
    }
    if(fib)FreeDosObject(DOS_FIB,fib);UnLock(lock);return reserved;
}
static Object *navigation_delete_window,*navigation_delete_path,*navigation_delete_name,*navigation_delete_ok,*navigation_delete_cancel;
static char navigation_delete_target[PATH_SIZE],navigation_delete_caption[320];
static int navigation_delete_scope;
static int navigation_store(const char *target,const char *file,const char *setting)
{
    char path[PATH_SIZE];join(path,target,file);
    if(!save_text(path,setting,32)){message("Cannot save this change. The previous visibility/state is retained.");return 0;}
    if(agent_group.count && (agent_tab_find(&agent_group,target)>=0 || !strcmp(project,target)))agent_tabs_reset();
    navigation_rebuild();flow_changed();return 1;
}
static void navigation_delete_finish(int confirm)
{
    char target[PATH_SIZE];int scope=navigation_delete_scope;
    strcpy(target,navigation_delete_target);*navigation_delete_target=0;
    if(navigation_delete_window)set(navigation_delete_window,MUIA_Window_Open,FALSE);
    if(!confirm || !*target)return;
    if(!managed_path(target) || !exists(target)){message("The workspace is no longer available. Nothing was deleted.");return;}
    if(navigation_reserved(target,scope)){message("Cannot delete queued/running work. Finish jobs and use EndCLI in open Shells first.");return;}
    /* The target is captured when the requester opens, even if the user has
     * selected another workspace by the time they confirm. */
    if((!strcmp(target,current) || (scope && !strncmp(current,target,strlen(target)) && current[strlen(target)]=='/')) && !save_current())return;
    if(navigation_store(target,scope?".trash-project":".trash-task","1"))
        message("Removed to Termic's Trash view. Files remain in their original drawer. Select Show: Trash to restore.");
}
static void navigation_delete_open(const char *target,int scope)
{
    char parent[PATH_SIZE],file[PATH_SIZE],*sub,*name,*parent_name;
    if(navigation_reserved(target,scope)){message("Cannot delete queued/running work. Finish jobs and use EndCLI in open Shells first.");return;}
    if(!navigation_delete_window) {
        navigation_delete_window=ResponsiveWindowObject,MUIA_Window_Title,"Termic: Delete",
            MUIA_Window_Width,440,MUIA_Window_Height,180,
            WindowContents,VGroup,
            Child,label("Remove this item from the Workspace/task list?"),
            Child,navigation_delete_name=elastic_label(""),
            Child,navigation_delete_path=elastic_label(""),
            Child,label("Files stay in their original drawer.\nRestore using Show: Trash. No disk space is freed."),
            Child,HGroup,Child,navigation_delete_ok=button("Delete",NAV_DELETE_CONFIRM),
            Child,navigation_delete_cancel=button("Cancel",NAV_DELETE_CANCEL),End,End,End;
        if(!navigation_delete_window){message("Cannot open the delete requester. Nothing changed.");return;}
        DoMethod(app,OM_ADDMEMBER,navigation_delete_window);
        notify(navigation_delete_window,MUIA_Window_CloseRequest,TRUE,NAV_DELETE_CANCEL);
        notify(navigation_delete_window,MUIA_Window_InputEvent,(ULONG)"-repeat esc",NAV_DELETE_CANCEL);
    }
    strcpy(navigation_delete_target,target);navigation_delete_scope=scope;
    strcpy(parent,target);sub=strstr(parent,"/Tasks/");if(sub)*sub=0;
    join(file,target,"name.txt");name=read_value(file,120);
    join(file,parent,"name.txt");parent_name=read_value(file,120);
    if(scope)snprintf(navigation_delete_caption,sizeof(navigation_delete_caption),"Workspace: %s",name && *name?name:FilePart(target));
    else snprintf(navigation_delete_caption,sizeof(navigation_delete_caption),"Task: %s\nWorkspace: %s",sub?(name && *name?name:FilePart(target)):"Main workspace",
                  parent_name && *parent_name?parent_name:FilePart(parent));
    set(navigation_delete_name,MUIA_Text_Contents,navigation_delete_caption);set(navigation_delete_name,MUIA_ShortHelp,navigation_delete_caption);
    free(name);free(parent_name);
    set(navigation_delete_window,MUIA_Window_Title,scope?"Termic: Delete Workspace":"Termic: Delete task");
    set(navigation_delete_path,MUIA_Text_Contents,navigation_delete_target);
    set(navigation_delete_path,MUIA_ShortHelp,navigation_delete_target);
    set(navigation_delete_window,MUIA_Window_Open,TRUE);
    set(navigation_delete_window,MUIA_Window_ActiveObject,navigation_delete_cancel);
}
static void navigation_organise(ULONG id)
{
    int scope=id==NAV_HIDE_PROJECT || id==NAV_ARCHIVE_PROJECT || id==NAV_DELETE_PROJECT;
    int flag;const char *target=scope?project:current,*file;
    if(id==NAV_DELETE_CONFIRM || id==NAV_DELETE_CANCEL){navigation_delete_finish(id==NAV_DELETE_CONFIRM);return;}
    if(!*target || !managed_path(target) || !exists(target)){message("Select an available Workspace or task first.");return;}
    if(id==NAV_DELETE_PROJECT || id==NAV_DELETE_TASK) {
        if(navigation_deleted(target,scope)) {
            if(navigation_store(target,scope?".trash-project":".trash-task","0"))
                message("Restored from Trash. Previous hidden/archive settings are retained; Show: All reveals inactive items.");
        } else navigation_delete_open(target,scope);
        return;
    }
    if(id==NAV_HIDE_PROJECT || id==NAV_HIDE_TASK) {
        flag=navigation_hidden(target,scope);file=scope?".hide-project":".hide-task";
        if(navigation_store(target,file,flag?"0":"1"))
            message(flag?"Shown again when its parent/filter permits. Editor contents are unchanged.":
                "Hidden from Active view. Use Show: Hidden or All and the Show command to reveal it. Running work continues.");
        return;
    }
    if(id!=NAV_ARCHIVE_PROJECT && id!=NAV_ARCHIVE_TASK)return;
    if(navigation_reserved(target,scope)){message("Cannot archive queued/running work. Finish jobs and use EndCLI in open Shells first.");return;}
    if(!save_current())return;
    flag=navigation_archived(target,scope);file=scope?".archive-project":"state.txt";
    if(navigation_store(target,file,scope?(flag?"0":"1"):(flag?"Ready":"Archived")))
        message(flag?"Restored. Tasks return to Backlog; a Workspace's child statuses stay unchanged.":
            "Archived without deleting files. Use Show: Archived or All and Restore to bring it back.");
}
