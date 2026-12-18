/* A group is a set of task links. Git commands still target one task at a time. */
#include "repository_group.h"
enum {RG_OPEN=7600,RG_PROJECT,RG_SELECT,RG_ADD,RG_REMOVE,RG_SET_PORT,RG_SWITCH,RG_GIT,
      RG_SEARCH,RG_STATUS,RG_DIFF,RG_SAVE,RG_PAGE,RG_PICK_TASK,RG_QUEUE,RG_DASH,RG_FILTER,RG_ROW,RG_DETAILS,RG_REFRESH,RG_BACK,RG_CANCEL};
static Object *rg_window,*rg_projects,*rg_tasks,*rg_members,*rg_note,
              *rg_port_box,*rg_query,*rg_unlink,*rg_agent_label;
static struct RepoGroup rg_data;
static char (*rg_choices)[PATH_SIZE],rg_active[PATH_SIZE],rg_file[PATH_SIZE],*rg_original;
static int rg_count,rg_project_map[MAX_ITEMS],rg_projects_count;
static void rg_notice(const char *text){set(rg_note,MUIA_Text_Contents,text);}

enum {RG_MEMBERS,RG_WORKSPACES,RG_TASKS,RG_BRIEF_PAGE,RG_REPORTS};
static const char *rg_pages[]={"Group members","Workspaces","Available tasks","Shared brief","Pi reports",NULL};
static Object *rg_body,*rg_picker,*rg_lists,*rg_panels[5],*rg_labels[4],*rg_controls,*rg_port_row,*rg_link,*rg_open_button;
static int rg_page=-2;
static void rg_layout(void)
{
    int i,page;struct Window *w;
    if(!rg_choices || !(w=(struct Window *)value(rg_window,MUIA_Window_Window)))return;
    page=w->Width<620 || w->Height<350?(int)value(rg_picker,MUIA_Cycle_Active):-1;
    if(page==rg_page)return;
    rg_page=page;
    DoMethod(rg_body,MUIM_Group_InitChange);
    set(rg_picker,MUIA_ShowMe,page>=0);
    for(i=0;i<4;i++)set(rg_labels[i],MUIA_ShowMe,page<0);
    set(rg_lists,MUIA_ShowMe,page<=RG_TASKS);
    for(i=0;i<5;i++)set(rg_panels[i],MUIA_ShowMe,page<0 || i==page);
    set(rg_controls,MUIA_ShowMe,page<=RG_MEMBERS || page==RG_TASKS);
    set(rg_port_row,MUIA_ShowMe,page<=RG_MEMBERS);
    set(rg_link,MUIA_ShowMe,page<0 || page==RG_TASKS);
    set(rg_open_button,MUIA_Text_Contents,page<0?"Open member":"Open");
    DoMethod(rg_body,MUIM_Group_ExitChange);
}
static void rg_show(int page)
{
    set(rg_picker,MUIA_Cycle_Active,page);
    rg_layout();
}
static int rg_build(void)
{
    Object *projects,*tasks,*members;
    /* Keep navigation and actions outside the one scrollable area. */
    rg_window=MUI_NewObject(MUIC_Window,MUIA_Window_Title,"Termic: Repository group",
        MUIA_Window_ID,MAKE_ID('T','R','G','P'),MUIA_Window_Width,822,MUIA_Window_Height,444,
        WindowContents,rg_body=VGroup,
        Child,rg_note=elastic_label("Choose a Workspace and task to link."),
        Child,rg_picker=cycle(rg_pages),
        Child,mui_viewport(VGroup,
        Child,rg_lists=HGroup,MUIA_Weight,60,
          Child,rg_panels[RG_WORKSPACES]=VGroup,MUIA_Weight,24,Child,rg_labels[1]=label("Workspaces"),Child,projects=list(&rg_projects),End,
          Child,rg_panels[RG_TASKS]=VGroup,MUIA_Weight,27,Child,rg_labels[2]=label("Available tasks"),Child,tasks=list(&rg_tasks),End,
          Child,rg_panels[RG_MEMBERS]=VGroup,MUIA_Weight,49,Child,rg_labels[0]=label("Group members"),Child,members=list(&rg_members),End,
        End,
        Child,rg_panels[RG_BRIEF_PAGE]=VGroup,Child,rg_labels[3]=label("Shared brief"),Child,editor(&rg_description,0),End,
        Child,rg_panels[RG_REPORTS]=VGroup,Child,rg_query=entry(257),Child,HGroup,Child,button("Find on Pi",RG_SEARCH),
            Child,button("Git status",RG_STATUS),Child,button("Diff",RG_DIFF),Child,button("GitHub...",RG_DASH),End,
            Child,HGroup,Child,rg_agent_label=elastic_label(""),Child,button("Queue copies",RG_QUEUE),End,End,
        End),
        Child,rg_controls=HGroup,Child,rg_link=button("Link task",RG_ADD),
            Child,rg_port_row=HGroup,Child,rg_unlink=button("Unlink",RG_REMOVE),
            Child,HVSpace,Child,label("Server port"),Child,rg_port_box=entry(6),Child,button("Set",RG_SET_PORT),End,End,
        Child,HGroup,Child,rg_open_button=button("Open member",RG_SWITCH),
            Child,button("Member Git",RG_GIT),Child,button("Save",RG_SAVE),Child,button("Cancel",RG_CANCEL),End,
        End,TAG_DONE);
    if(!rg_window)return 0;
    DoMethod(app,OM_ADDMEMBER,rg_window);
    notify(rg_window,MUIA_Window_CloseRequest,TRUE,RG_CANCEL);
    notify(rg_window,MUIA_Window_InputEvent,(ULONG)"-repeat esc",RG_CANCEL);
    notify(rg_projects,MUIA_List_Active,MUIV_EveryTime,RG_PROJECT);
    notify(rg_members,MUIA_List_Active,MUIV_EveryTime,RG_SELECT);
    notify(rg_picker,MUIA_Cycle_Active,MUIV_EveryTime,RG_PAGE);
    notify(projects,MUIA_Listview_DoubleClick,TRUE,RG_PICK_TASK);
    notify(tasks,MUIA_Listview_DoubleClick,TRUE,RG_ADD);
    notify(members,MUIA_Listview_DoubleClick,TRUE,RG_SWITCH);
    notify(rg_query,MUIA_String_Acknowledge,MUIV_EveryTime,RG_SEARCH);
    notify(rg_port_box,MUIA_String_Acknowledge,MUIV_EveryTime,RG_SET_PORT);
    set(rg_query,MUIA_ShortHelp,"Search the most recent Pi index for each linked task. No files are uploaded.");
    set(rg_port_box,MUIA_ShortHelp,"Record a distinct port for this member. Leave blank and press Set to remove it. No server starts.");
    set(rg_description,MUIA_ShortHelp,"Shared planning notes. Copy selected text into a task when needed. Never sent automatically.");
    return 1;
}
static int rg_available(const char *path,int project_scope)
{
    return !navigation_deleted(path,project_scope) && !navigation_archived(path,project_scope) &&
           !navigation_hidden(path,project_scope);
}
/* Resolve saved links through the Workspace list, never through an arbitrary assign. */
static int rg_parent(const char *path)
{
    int i;size_t n;const char *tail;
    if(!managed_path(path))return -1;
    for(i=0;i<project_count;i++){
        n=strlen(project_paths[i]);
        if(strncmp(path,project_paths[i],n))continue;
        tail=path+n;
        if(*tail && (strncmp(tail,"/Tasks/",7) || !tail[7] || strpbrk(tail+7,"/:")))continue;
        if(!rg_available(project_paths[i],1) || !exists(path) || !rg_available(path,0))return -1;
        return i;
    }
    return -1;
}
static void rg_candidates(void)
{
    int i,n=value(rg_projects,MUIA_List_Active);
    char base[PATH_SIZE],path[PATH_SIZE],*title;
    rg_count=0;DoMethod(rg_tasks,MUIM_List_Clear);
    if(n<0 || n>=rg_projects_count)return;
    strcpy(rg_choices[0],project_paths[rg_project_map[n]]);
    join(base,rg_choices[0],"Tasks");scan_drawers(base,rg_choices+1,&rg_count);rg_count++;
    set(rg_tasks,MUIA_List_Quiet,TRUE);
    for(i=0,n=0;i<rg_count;i++){
        if(!rg_available(rg_choices[i],0))continue;
        if(i!=n)strcpy(rg_choices[n],rg_choices[i]);
        join(path,rg_choices[i],"name.txt");title=i?read_value(path,120):NULL;
        DoMethod(rg_tasks,MUIM_List_InsertSingle,i?(title?title:FilePart(rg_choices[i])):"Workspace root",MUIV_List_Insert_Bottom);
        free(title);n++;
    }
    rg_count=n;set(rg_tasks,MUIA_List_Quiet,FALSE);
}
static void rg_selected(void)
{
    int i=value(rg_members,MUIA_List_Active);
    char text[8]="";
    if(i>=0 && i<rg_data.count && rg_data.port[i])snprintf(text,sizeof(text),"%d",rg_data.port[i]);
    set(rg_port_box,MUIA_String_Contents,text);
    set(rg_unlink,MUIA_Disabled,i<=0);
}
static void rg_rows(int selected)
{
    char row[PATH_SIZE+40],suffix[24];int i;
    set(rg_members,MUIA_List_Quiet,TRUE);DoMethod(rg_members,MUIM_List_Clear);
    for(i=0;i<rg_data.count;i++){
        const char *name=rg_data.member[i];
        if(!strncmp(name,project_root,strlen(project_root)) && name[strlen(project_root)]=='/')name+=strlen(project_root)+1;
        *suffix=0;
        if(rg_data.port[i])snprintf(suffix,sizeof(suffix),"   :%d",rg_data.port[i]);
        snprintf(row,sizeof(row),"%s%s%s",i?"    ":"Lead    ",name,suffix);
        DoMethod(rg_members,MUIM_List_InsertSingle,row,MUIV_List_Insert_Bottom);
    }
    set(rg_members,MUIA_List_Quiet,FALSE);set(rg_members,MUIA_List_Active,selected);rg_selected();
}
static void rg_close(void)
{
    set(rg_window,MUIA_Window_Open,FALSE);set(win,MUIA_Window_Sleep,FALSE);
    free(rg_choices);rg_choices=NULL;free(rg_original);rg_original=NULL;
}
static const struct AgentProfile *rg_profile(void);
static void rg_open(void)
{
    char path[PATH_SIZE],*title;int i,selected=0;
    const char *lead=current;
    if(rg_choices || !save_current())return;
    if(!rg_window && !rg_build()){message("Cannot open Repository group.");return;}
    if(*rg_active && strcmp(rg_active,current) && rg_parent(rg_active)>=0)lead=rg_active;
    join(rg_file,lead,".repo-group.json");rg_original=read_text(rg_file,RG_LIMIT);
    if((!rg_original && exists(rg_file)) || !rg_read(&rg_data,lead,rg_original) ||
       rg_index(&rg_data,current)<0){
        free(rg_original);rg_original=NULL;
        if(lead!=current){*rg_active=0;rg_open();return;}
        message("Cannot read this repository group. Saved links were preserved.");return;
    }
    rg_choices=malloc((MAX_ITEMS+1)*PATH_SIZE);
    if(!rg_choices){free(rg_original);rg_original=NULL;message("Not enough memory for task list.");return;}
    rg_projects_count=0;DoMethod(rg_projects,MUIM_List_Clear);
    for(i=0;i<project_count;i++){
        if(!rg_available(project_paths[i],1))continue;
        if(!strcmp(project_paths[i],project))selected=rg_projects_count;
        rg_project_map[rg_projects_count++]=i;
        join(path,project_paths[i],"name.txt");title=read_value(path,120);
        DoMethod(rg_projects,MUIM_List_InsertSingle,title?title:FilePart(project_paths[i]),MUIV_List_Insert_Bottom);
        free(title);
    }
    SetAttrs(rg_projects,MUIA_NoNotify,TRUE,MUIA_List_Active,selected,TAG_DONE);rg_candidates();
    rg_rows(rg_index(&rg_data,current));set(rg_description,MUIA_TextEditor_Contents,rg_data.brief);
    set(rg_query,MUIA_String_Contents,"");
    set(rg_agent_label,MUIA_Text_Contents,rg_profile()?rg_profile()->name:"Select a coding agent first");
    set(rg_agent_label,MUIA_ShortHelp,"Queue copies creates one task per member with the shared brief. Review before Resume.");
    rg_notice("Open, reports and queue also save your group.");
    rg_page=-2;SetAttrs(rg_picker,MUIA_NoNotify,TRUE,MUIA_Cycle_Active,RG_MEMBERS,TAG_DONE);
    set(win,MUIA_Window_Sleep,TRUE);set(rg_window,MUIA_Window_Open,TRUE);
    if(!value(rg_window,MUIA_Window_Open)){rg_close();message("Cannot display Repository group.");}
    else rg_layout();
}
static int rg_save(void)
{
    char *brief,*before,*saved;int ok;
    if(rg_parent(rg_data.member[0])<0 || busy(rg_data.member[0])){
        rg_notice("The lead must be available and idle to save.");return 0;
    }
    brief=(char *)DoMethod(rg_description,MUIM_TextEditor_ExportText);
    if(!brief)return 0;
    if(strlen(brief)>RG_BRIEF){FreeVec(brief);rg_notice("Keep the brief under 4096 bytes.");return 0;}
    strcpy(rg_data.brief,brief);FreeVec(brief);
    before=read_text(rg_file,RG_LIMIT);
    ok=rg_original?(before && !strcmp(before,rg_original)):!exists(rg_file);
    free(before);
    if(!ok){rg_notice("Group changed on disk. Copy your notes and reopen.");return 0;}
    saved=rg_write(&rg_data);
    ok=saved && ((rg_original && !strcmp(saved,rg_original)) || save_text(rg_file,saved,RG_LIMIT));
    if(!ok){free(saved);rg_notice("Could not save this group.");return 0;}
    free(rg_original);rg_original=saved;
    strcpy(rg_active,rg_data.member[0]);return 1;
}
static char *rg_request(int id,const char *query)
{
    char name[PATH_SIZE],*wire=NULL;
    cJSON *job=cJSON_CreateObject(),*options,*members,*member;
    BPTR lock;int i,ok;
    options=cJSON_AddObjectToObject(job,"options");members=cJSON_AddArrayToObject(options,"members");
    if(!members || !cJSON_AddStringToObject(job,"action","group") ||
       !cJSON_AddStringToObject(options,"mode",id==RG_SEARCH?"search":id==RG_STATUS?"status":id==RG_REFRESH?"github":"diff") ||
       !cJSON_AddStringToObject(options,"query",id==RG_SEARCH?query:""))goto done;
    for(i=0;i<rg_data.count;i++){
        if(rg_parent(rg_data.member[i])<0)goto done;
        lock=Lock((STRPTR)rg_data.member[i],ACCESS_READ);
        if(!lock)goto done;
        ok=NameFromLock(lock,name,sizeof(name));UnLock(lock);if(!ok)goto done;
        member=cJSON_CreateString(name);
        if(!member || !cJSON_AddItemToArray(members,member)){cJSON_Delete(member);goto done;}
    }
    wire=cJSON_PrintUnformatted(job);
done:
    cJSON_Delete(job);return wire;
}
#include "group_agents.h"
#include "group_dashboard.h"
static void rg_event(int id)
{
    int i,parent;char path[PATH_SIZE],*wire;const char *query;
    if(id==RG_OPEN){rg_open();return;}
    if(!rg_choices)return;
    if(id==RG_CANCEL){rg_close();return;}
    if(id==RG_QUEUE){
        if(rg_queue_copies()){
            rg_close();flow_changed();flow_event(Q_OPEN);
            message("Group copies queued and paused. Review the queue before Resume.");
        }
        return;
    }
    if(id==RG_DASH){dashboard_open();return;}
    if(id==RG_BACK){dashboard_close();return;}
    if(id==RG_FILTER){dashboard_filter();return;}
    if(id==RG_ROW){dashboard_focus();return;}
    if(id==RG_DETAILS){
        i=dashboard_member();if(i<0)return;
        dashboard_close();set(rg_members,MUIA_List_Active,i);id=RG_GIT;
    }
    if(id==RG_REFRESH)dashboard_close();
    if(id==RG_PAGE){rg_layout();return;}
    if(id==RG_PICK_TASK){rg_show(RG_TASKS);return;}
    if(id==RG_PROJECT){rg_candidates();return;}
    if(id==RG_SELECT){rg_selected();return;}
    i=value(rg_members,MUIA_List_Active);
    if(id==RG_ADD){
        i=value(rg_tasks,MUIA_List_Active);
        if(i<0 || i>=rg_count){rg_notice("Choose a task to link.");return;}
        if(!rg_add(&rg_data,rg_choices[i])){rg_notice("Choose a distinct task. Groups hold up to eight members.");return;}
        rg_rows(rg_data.count-1);rg_show(RG_MEMBERS);rg_notice("Linked. Save to keep this group.");return;
    }
    if(id==RG_REMOVE){
        if(rg_remove(&rg_data,i)){rg_rows(0);rg_notice("Link removed. All files and branches are intact.");}return;
    }
    if(id==RG_SET_PORT){
        if(!rg_port(&rg_data,i,(char *)value(rg_port_box,MUIA_String_Contents))){
            rg_notice("Use a unique port from 1 to 65535, or leave it blank.");return;}
        rg_rows(i);rg_notice("Port recorded. No server was started.");return;
    }
    if(id==RG_SAVE){if(rg_save())rg_close();return;}
    if(id==RG_SWITCH || id==RG_GIT){
        if(i<0 || i>=rg_data.count || (parent=rg_parent(rg_data.member[i]))<0){
            rg_notice("Choose an available task. Restore or unlink missing members.");return;}
        if(!save_current() || !rg_save())return;
        rg_close();
        if(strcmp(current,rg_data.member[i])){
            strcpy(project,project_paths[parent]);scan_tasks();navigation_expand(project,1);
            navigation_rebuild();load_workspace(rg_data.member[i]);
        }
        if(id==RG_GIT)git_event(GT_OPEN);
        return;
    }
    query=(char *)value(rg_query,MUIA_String_Contents);
    if(id==RG_SEARCH && !query[strspn(query," \t")]){rg_notice("Enter a search term first.");return;}
    if(rg_data.count<2 || rg_index(&rg_data,current)<0 || busy(current)){
        rg_notice("Link at least two tasks including the current idle task.");return;}
    wire=rg_request(id,query);
    if(!wire){rg_notice("Check that all members are available. Restore or unlink missing tasks.");return;}
    if(!rg_save()){free(wire);return;}
    join(path,current,".pi-request");
    if(save_text(path,wire,8192)){rg_close();launch("--pi-job",2);}
    else rg_notice("Could not write the Pi request.");
    free(wire);
}
