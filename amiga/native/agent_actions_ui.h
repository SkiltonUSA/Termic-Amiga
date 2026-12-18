static int agent_tab_available(const char *path)
{
    return managed_path(path) && exists(path) &&
        !navigation_deleted(project,1) && !navigation_archived(project,1) &&
        !navigation_hidden(project,1) && !navigation_deleted(path,0) &&
        !navigation_archived(path,0) && !navigation_hidden(path,0);
}
static void agent_tab_event(int id)
{
    char path[PATH_SIZE],*key;
    int k=id-AT_FIRST;
    if(id==AT_DISMISS){agent_tabs_reset();return;}
    if(id==AT_CHILD){
        if(!agent_tab_available(current) || navigation_reserved(current,0)){
            message("Select an active, idle task and end its Shell before creating a child.");return;
        }
        workspace_form_open(3,current);return;
    }
    if(id==AT_PARENT){
        join(path,current,".agent-parent");key=read_value(path,PATH_SIZE-1);
        k=agent_parent_index(key,task_paths,task_count);free(key);
        if(k<0 || !strcmp(current,task_paths[k])){message("No parent task found in this Workspace.");return;}
        strcpy(path,task_paths[k]);
    }else{
        if(k<0 || k>=agent_group.count || agent_tab_find(&agent_group,current)<0)return;
        strcpy(path,agent_group.items[k].path);
        if(!strcmp(current,path)){agent_tabs_render(NULL);return;}
    }
    if(!agent_tab_available(path)){
        agent_tabs_reset();message("Task unavailable. Check the Workspace and its visibility filters.");return;
    }
    if(!save_current()){agent_tabs_render(NULL);return;}
    if(id==AT_PARENT)agent_tabs_pair(path,FilePart(path));
    load_workspace(path);workspace_select(0);
}
