/* Live mirror is a Pi job. Opening the dialog never starts a transfer. */
enum {LM_OPEN=7700, LM_START, LM_REPORT, LM_STOP, LM_CLOSE};
static Object *lm_window,*lm_task,*lm_workspace,*lm_start,*lm_note;
static char lm_owner[PATH_SIZE];

static int lm_build(void)
{
    lm_window=MUI_NewObject(MUIC_Window,MUIA_Window_Title,"Termic: Live mirror",
        MUIA_Window_ID,MAKE_ID('T','L','M','R'),MUIA_Window_Width,392,
        WindowContents,VGroup,
          Child,VGroup,GroupFrameT("Pi checkouts"),
            Child,HGroup,Child,label("From task"),Child,lm_task=elastic_label(""),End,
            Child,HGroup,Child,label("To Workspace"),Child,lm_workspace=elastic_label(""),End,
          End,
          Child,label("Both checkouts need the same GitHub origin."),
          Child,label("Sync Amiga edits to the task first."),
          Child,label("Stop restores the original Workspace."),
          Child,lm_note=elastic_label(""),
          Child,HGroup,
            Child,lm_start=button("Start",LM_START),Child,button("Status",LM_REPORT),
            Child,button("Stop",LM_STOP),Child,button("Close",LM_CLOSE),
          End,
        End,TAG_DONE);
    if(!lm_window)return 0;
    DoMethod(app,OM_ADDMEMBER,lm_window);
    notify(lm_window,MUIA_Window_CloseRequest,TRUE,LM_CLOSE);
    notify(lm_window,MUIA_Window_InputEvent,(ULONG)"-repeat esc",LM_CLOSE);
    set(lm_start,MUIA_ShortHelp,"Preview this task in the Workspace on the Pi. No Amiga files are sent.");
    return 1;
}
static const char *lm_request(int id)
{
    switch(id){
    case LM_START:return "{\"action\":\"mirror\",\"options\":{\"operation\":\"start\"}}";
    case LM_REPORT:return "{\"action\":\"mirror\",\"options\":{\"operation\":\"report\"}}";
    case LM_STOP:return "{\"action\":\"mirror\",\"options\":{\"operation\":\"stop\"}}";
    }
    return NULL;
}
static void lm_close(void)
{
    set(lm_window,MUIA_Window_Open,FALSE);
    set(win,MUIA_Window_Sleep,FALSE);
}
static void lm_event(int id)
{
    char path[PATH_SIZE];const char *request;int parent,child;
    if(id==LM_OPEN){
        parent=rg_parent(current);
        if(parent<0){message("Choose a Workspace or task first.");return;}
        if(!lm_window && !lm_build()){message("Cannot create Live mirror.");return;}
        strcpy(lm_owner,current);
        child=strcmp(lm_owner,project_paths[parent])!=0;
        set(lm_task,MUIA_Text_Contents,child?FilePart(lm_owner):"Select a task to start");
        set(lm_workspace,MUIA_Text_Contents,FilePart(project_paths[parent]));
        set(lm_task,MUIA_ShortHelp,lm_owner);
        set(lm_workspace,MUIA_ShortHelp,project_paths[parent]);
        set(lm_start,MUIA_Disabled,!child);
        set(lm_note,MUIA_Text_Contents,"Status shows the result in the Build log.");
        set(win,MUIA_Window_Sleep,TRUE);
        set(lm_window,MUIA_Window_Open,TRUE);
        if(!value(lm_window,MUIA_Window_Open)){lm_close();message("Cannot display Live mirror.");}
        return;
    }
    if(!lm_window || !value(lm_window,MUIA_Window_Open))return;
    if(id==LM_CLOSE){lm_close();return;}
    request=lm_request(id);
    if(!request || (id==LM_START && value(lm_start,MUIA_Disabled)))return;
    if(strcmp(current,lm_owner) || busy(current)){
        set(lm_note,MUIA_Text_Contents,"Reopen on the same task when idle.");return;
    }
    join(path,current,".pi-request");
    if(!save_text(path,request,8192)){set(lm_note,MUIA_Text_Contents,"Cannot save the Pi request.");return;}
    lm_close();
    launch("--pi-job",2);
}
