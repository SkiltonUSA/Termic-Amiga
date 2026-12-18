/* Studio313, Dominic Skilton - 17 December 2026
 * - Compare saved responses without running an agent.
 * - Keep every source copy intact when choosing a winner.
 * Licence AGPL-3.0-or-later. */
static Object *compare_window,*compare_list,*compare_left,*compare_right,*compare_note;
static char compare_root[PATH_SIZE],compare_task[PATH_SIZE],compare_other[PATH_SIZE];

static int chat_locked(void)
{
    int i;
    if(!*current || busy(current) || worker_registered(current) || navigation_queue_reserved(current))return 1;
    for(i=0;i<message_queue.count;i++)
        if(message_queue.items[i].state!=MESSAGE_SENT && !strcmp(message_queue.items[i].path,current))return 1;
    for(i=0;i<schedules.count;i++){
        struct Schedule *s=schedules.items+i;
        if(s->action==SCHED_MESSAGE && (s->enabled || s->state==SCHED_RUNNING) && !strcmp(s->source,current))return 1;
    }
    return 0;
}
static void chat_change(int id)
{
    unsigned slot=id==CHAT_NEXT?chat_slot%CHAT_COUNT+1:value(chat_picker,MUIA_Cycle_Active)+1;
    char path[PATH_SIZE],marker[2];
    if(slot==chat_slot)return;
    SetAttrs(chat_picker,MUIA_NoNotify,TRUE,MUIA_Cycle_Active,chat_slot?chat_slot-1:0,TAG_DONE);
    if(chat_locked()){message("Finish queued work and pause scheduled messages before switching chats.");return;}
    if(!save_current())return;
    if(!chat_file(path,sizeof(path),current,slot,"transcript.txt"))goto fail;
    if(slot>1){
        snprintf(path,sizeof(path),"%s/.chat%u",current,slot);
        if(!mkdir_safe(path))goto fail;
    }
    marker[0]='0'+slot;marker[1]=0;
    join(path,current,".conversation");
    if(!save_text(path,marker,1))goto fail;
    chat_display(slot);status_refresh();workspace_select(0);
    message("Chat selected. Source, task instructions and build log are shared.");
    return;
fail:
    message("Cannot save this conversation selection. Check the task drawer.");
}

static void compare_show(Object *view,const char *task)
{
    char path[PATH_SIZE],*text=NULL,*p;
    if(*task && chat_file(path,sizeof(path),task,chat_read(task),"transcript.txt"))
        text=read_text(path,RESPONSE_LIMIT);
    /* A provider's escape sequences must never become MUI formatting. */
    if(text)for(p=text;*p;p++)if((unsigned char)*p<32 && *p!='\n' && *p!='\t')*p=' ';
    set(view,MUIA_TextEditor_Contents,text?text:"No saved conversation available.");
    free(text);
}
static int compare_build(void)
{
    compare_window=ResponsiveWindowObject,MUIA_Window_Title,"Termic: Compare agents",
        MUIA_Window_ID,MAKE_ID('T','C','M','P'),MUIA_Window_Width,900,MUIA_Window_Height,540,
        WindowContents,VGroup,Child,compare_note=elastic_label("Choose another task"),
        Child,list(&compare_list),Child,HGroup,MUIA_Weight,300,
        Child,VGroup,Child,label("Current chat"),Child,editor(&compare_left,1),End,
        Child,VGroup,Child,label("Selected chat"),Child,editor(&compare_right,1),End,End,
        Child,HGroup,Child,button("Keep current",COMPARE_KEEP),Child,button("Use selected",COMPARE_USE),
        Child,button("Close",COMPARE_CLOSE),End,End,End;
    if(!compare_window)return 0;
    DoMethod(app,OM_ADDMEMBER,compare_window);
    notify(compare_window,MUIA_Window_CloseRequest,TRUE,COMPARE_CLOSE);
    notify(compare_window,MUIA_Window_InputEvent,(ULONG)"-repeat esc",COMPARE_CLOSE);
    notify(compare_list,MUIA_List_Active,MUIV_EveryTime,COMPARE_SELECT);
    return 1;
}
static void compare_title(char *out,int index)
{
    char path[PATH_SIZE],*name;
    if(index<0){strcpy(out,"None");return;}
    if(!index){strcpy(out,"Main workspace");return;}
    join(path,task_paths[index],"name.txt");
    name=read_value(path,120);
    snprintf(out,121,"%s",name && *name?name:FilePart(task_paths[index]));
    free(name);
}
static void compare_event(int id)
{
    int i;
    char path[PATH_SIZE],title[121],previous[121],*winner,*entry=NULL;
    const char *key,*choice;
    if(id==COMPARE_CLOSE){set(compare_window,MUIA_Window_Open,FALSE);return;}
    if(id==COMPARE_OPEN){
        if(!*current || !agent_parent_key(project,current) || busy(current) || !save_current()){message("Select an idle saved task to compare.");return;}
        if(!compare_window && !compare_build())return;
        strcpy(compare_task,current);strcpy(compare_root,project);*compare_other=0;
        join(path,project,".agent-winner");winner=read_value(path,PATH_SIZE-1);
        set(compare_list,MUIA_List_Quiet,TRUE);DoMethod(compare_list,MUIM_List_Clear);
        for(i=0;i<task_count;i++){
            key=agent_parent_key(project,task_paths[i]);
            if(key && strcmp(task_paths[i],current) && agent_tab_available(task_paths[i])){
                compare_title(title,i);
                /* Resolve by the stable key even if the task list is reordered. */
                snprintf(path,sizeof(path),"%s   | %s",title,key);
                DoMethod(compare_list,MUIM_List_InsertSingle,path,MUIV_List_Insert_Bottom);
            }
        }
        set(compare_list,MUIA_List_Quiet,FALSE);
        compare_title(title,agent_parent_index(agent_parent_key(project,current),task_paths,task_count));
        compare_title(previous,agent_parent_index(winner,task_paths,task_count));
        snprintf(path,sizeof(path),"Current: %s    Winner: %s",title,previous);
        free(winner);set(compare_note,MUIA_Text_Contents,path);
        compare_show(compare_left,current);
        set(compare_right,MUIA_TextEditor_Contents,"Select another task. Choosing a winner keeps both copies.");
        set(compare_window,MUIA_Window_Open,TRUE);
        set(compare_list,MUIA_List_Active,0);
        return;
    }
    if(!value(compare_window,MUIA_Window_Open))return;
    if(strcmp(compare_task,current) || strcmp(compare_root,project)){
        set(compare_note,MUIA_Text_Contents,"Task changed. Reopen Compare agents.");return;
    }
    if(id==COMPARE_SELECT){
        *compare_other=0;
        DoMethod(compare_list,MUIM_List_GetEntry,value(compare_list,MUIA_List_Active),&entry);
        key=entry?strrchr(entry,'|'):NULL;
        if(!key || key[1]!=' ')return;
        i=agent_parent_index(key+2,task_paths,task_count);
        if(i<0 || !agent_tab_available(task_paths[i]))return;
        strcpy(compare_other,task_paths[i]);compare_show(compare_right,compare_other);return;
    }
    choice=id==COMPARE_USE?compare_other:current;
    if(!*compare_other || busy(current) || busy(compare_other) ||
       !agent_tab_available(choice) || !save_current()){
        set(compare_note,MUIA_Text_Contents,"Choose two saved idle tasks before picking a winner.");return;
    }
    key=agent_parent_key(project,choice);
    join(path,project,".agent-winner");
    if(!key || !save_text(path,key,PATH_SIZE-1)){set(compare_note,MUIA_Text_Contents,"Winner could not be saved.");return;}
    set(compare_window,MUIA_Window_Open,FALSE);
    agent_tabs_pair(compare_other,FilePart(compare_other));
    if(id==COMPARE_USE)load_workspace(compare_other);
    else workspace_heading();
    workspace_select(0);message("Winner saved and selected. Both source copies are intact.");
}
