/* Native Workspace/task details. Included after the worker and profile helpers. */
#include "workspace_form.h"
static Object *workspace_form_window,*workspace_form_mode,*workspace_form_title,
    *workspace_form_repository,*workspace_form_profile,*workspace_form_model,
    *workspace_form_context,*workspace_form_error,*workspace_form_ok,*workspace_form_cancel;
static char workspace_form_target[PATH_SIZE],workspace_form_parent[PATH_SIZE],workspace_form_source[PATH_SIZE];
static char workspace_form_context_caption[160];
static char workspace_form_auto[120],workspace_form_profile_ids[PROFILE_MAX][32];
static char workspace_form_profile_labels[PROFILE_MAX][200];
static const char *workspace_form_profile_names[PROFILE_MAX+1];
static int workspace_form_profiles,workspace_form_loading,workspace_child,workspace_draft;
static const char *workspace_form_modes[]={"New Workspace","Add Task","Edit Selected",NULL};
static void workspace_form_close(void)
{
    if(workspace_form_window)set(workspace_form_window,MUIA_Window_Open,FALSE);
    set(win,MUIA_Window_Sleep,FALSE);
}
static void workspace_form_notice(const char *text)
{set(workspace_form_error,MUIA_Text_Contents,text);}
static int workspace_form_profile_index(void)
{
    int i=value(workspace_form_profile,MUIA_Cycle_Active);
    return i>=0 && i<workspace_form_profiles?profile_find(&profile_live,workspace_form_profile_ids[i]):-1;
}
static void workspace_form_model_default(void)
{
    int i=workspace_form_profile_index();struct AgentProfile *p;
    if(i<0)return;p=&profile_live.items[i];
    set(workspace_form_model,MUIA_String_Contents,p->model);
    set(workspace_form_model,MUIA_Disabled,p->kind!=0 && !profile_is_relay(p->kind));
}
static void workspace_form_load(void)
{
    int mode=value(workspace_form_mode,MUIA_Cycle_Active),i,chosen=0;
    char path[PATH_SIZE],*raw,*id=NULL,*body=NULL;const char *target;
    cJSON *json,*field;
    workspace_form_loading=1;*workspace_form_auto=0;
    set(workspace_form_ok,MUIA_Disabled,FALSE);
    target=mode==2?workspace_form_target:mode==1?workspace_form_source:"";
    set(workspace_form_title,MUIA_String_Contents,"");
    SetAttrs(workspace_form_repository,MUIA_NoNotify,TRUE,MUIA_String_Contents,"",TAG_DONE);
    set(workspace_form_description,MUIA_TextEditor_Contents,"");
    if(mode==2 && *target) {
        join(path,target,"name.txt");raw=read_value(path,120);
        set(workspace_form_title,MUIA_String_Contents,raw?raw:FilePart(target));free(raw);
        join(path,target,"task.txt");body=read_text(path,8192);
        if(!body && exists(path))set(workspace_form_ok,MUIA_Disabled,TRUE);
        set(workspace_form_description,MUIA_TextEditor_Contents,body?body:"");free(body);
    }
    if(*target) {
        join(path,target,"agent-profile");id=read_value(path,31);
        join(path,target,".host-git.json");raw=read_text(path,8192);json=raw?cJSON_Parse(raw):NULL;free(raw);
        field=cJSON_GetObjectItem(json,"repository");
        if(cJSON_IsString(field))SetAttrs(workspace_form_repository,MUIA_NoNotify,TRUE,MUIA_String_Contents,field->valuestring,TAG_DONE);
        cJSON_Delete(json);
    }
    for(i=0;i<workspace_form_profiles;i++)if(!strcmp(workspace_form_profile_ids[i],id?id:PROFILE_DEFAULT))chosen=i;
    SetAttrs(workspace_form_profile,MUIA_NoNotify,TRUE,MUIA_Cycle_Active,chosen,TAG_DONE);free(id);workspace_form_model_default();
    if(*target) {
        join(path,target,".agent-model.json");raw=read_text(path,512);json=raw?cJSON_Parse(raw):NULL;free(raw);
        field=cJSON_GetObjectItem(json,"profile");
        if(cJSON_IsString(field) && !strcmp(field->valuestring,workspace_form_profile_ids[chosen])) {
            field=cJSON_GetObjectItem(json,"model");
            if(cJSON_IsString(field))set(workspace_form_model,MUIA_String_Contents,field->valuestring);
        }
        cJSON_Delete(json);
    }
    if(mode==0)strcpy(workspace_form_context_caption,"Create a Workspace in your Workspaces drawer.");
    else {
        join(path,mode==1?workspace_form_parent:workspace_form_target,"name.txt");raw=read_value(path,120);
        snprintf(workspace_form_context_caption,sizeof(workspace_form_context_caption),"%s: %s",
            mode==2 && strstr(workspace_form_target,"/Tasks/")?"Task":"Workspace",raw?raw:"Selected item");free(raw);
    }
    set(workspace_form_context,MUIA_Text_Contents,workspace_form_context_caption);
    set(workspace_form_context,MUIA_ShortHelp,mode==1?workspace_form_parent:workspace_form_target);
    set(workspace_form_ok,MUIA_Text_Contents,mode==2?"Save":"Create");
    workspace_form_notice(value(workspace_form_ok,MUIA_Disabled)?"Cannot read instructions safely; close and check this drawer.":"");workspace_form_loading=0;
}
static void workspace_form_open(int mode,const char *target)
{
    int i;struct NavigationRow *row;const char *selected;
    if(workspace_form_window && value(workspace_form_window,MUIA_Window_Open))return;
    if(!save_current())return;
    workspace_child=mode==3;
    workspace_draft=mode==4;
    if(workspace_child || workspace_draft)mode=1;
    row=navigation_row(value(navigation,MUIA_List_Active));
    selected=target?target:row?row->path:current;
    snprintf(workspace_form_target,sizeof(workspace_form_target),"%s",selected);
    snprintf(workspace_form_parent,sizeof(workspace_form_parent),"%s",project);
    if(target && mode==1 && !workspace_child && !workspace_draft)strcpy(workspace_form_parent,target);
    else if(row && !target)strcpy(workspace_form_parent,project_paths[row->project_index]);
    snprintf(workspace_form_source,sizeof(workspace_form_source),"%s",
        target && mode==1?target:selected);
    if(workspace_form_window) {
        DoMethod(app,OM_REMMEMBER,workspace_form_window);MUI_DisposeObject(workspace_form_window);
        workspace_form_window=NULL;workspace_form_description=NULL;
    }
    workspace_form_profiles=0;
    for(i=0;i<profile_live.count;i++) {
        struct AgentProfile *p=&profile_live.items[i];int n=workspace_form_profiles;
        if(p->kind!=0 && p->kind!=1 && !profile_is_relay(p->kind) && p->kind!=PROFILE_TINY)continue;
        strcpy(workspace_form_profile_ids[n],p->id);
        snprintf(workspace_form_profile_labels[n],200,"%s (%s)",p->name,*p->model?p->model:"default model");
        workspace_form_profile_names[n]=workspace_form_profile_labels[n];workspace_form_profiles++;
    }
    workspace_form_profile_names[workspace_form_profiles]=NULL;
    if(!workspace_form_profiles){message("Add an AI agent in Settings first.");return;}
    workspace_form_window=ResponsiveWindowObject,MUIA_Window_Title,"Termic: Workspace details",
        MUIA_Window_Width,560,MUIA_Window_Height,430,
        WindowContents,VGroup,
        Child,workspace_form_mode=cycle(workspace_form_modes),
        Child,workspace_form_context=elastic_label(""),
        Child,mui_viewport(VGroup,
            Child,label("Name"),Child,workspace_form_title=entry(120),
            Child,label("GitHub repository (optional)"),Child,workspace_form_repository=entry(224),
            Child,label("AI agent"),Child,workspace_form_profile=cycle(workspace_form_profile_names),
            Child,label("Model (blank uses provider default)"),Child,workspace_form_model=entry(128),
            Child,label("Description / task instructions"),Child,editor(&workspace_form_description,0),End),
        Child,workspace_form_error=elastic_label(""),
        Child,HGroup,MUIA_Group_SameSize,TRUE,
            Child,workspace_form_ok=button("Create",WF_SAVE),
            Child,workspace_form_cancel=button("Cancel",WF_CLOSE),End,End,End;
    if(!workspace_form_window){message("Cannot open Workspace details.");return;}
    DoMethod(app,OM_ADDMEMBER,workspace_form_window);
    set(workspace_form_mode,MUIA_Cycle_Active,mode);workspace_form_load();
    if(workspace_draft){
        set(workspace_form_mode,MUIA_Disabled,TRUE);
        set(workspace_form_repository,MUIA_Disabled,TRUE);
        set(workspace_form_window,MUIA_Window_Title,"Termic: GitHub task");
        workspace_form_notice("Create saves a local task. No agent or Git job will start.");
    }
    if(workspace_child){
        set(workspace_form_window,MUIA_Window_Title,"Termic: New child agent");
        set(workspace_form_mode,MUIA_Disabled,TRUE);
        SetAttrs(workspace_form_repository,MUIA_NoNotify,TRUE,MUIA_String_Contents,"",MUIA_Disabled,TRUE,TAG_DONE);
        set(workspace_form_context,MUIA_Text_Contents,"Independent source copy. Choose a profile and start it when ready.");
        set(workspace_form_context,MUIA_ShortHelp,workspace_form_source);
    }
    set(workspace_form_repository,MUIA_ShortHelp,"Paste https://github.com/owner/repository or owner/repository. A new Workspace title is suggested from the repository name. Git clones and worktrees live on the Pi; editable Amiga sources remain in this drawer.");
    set(workspace_form_model,MUIA_ShortHelp,"Task-local model ID for the selected agent. Blank uses its provider default. Shared agent settings are unchanged. Tiny uses its installed offline model.");
    notify(workspace_form_mode,MUIA_Cycle_Active,MUIV_EveryTime,WF_MODE);
    notify(workspace_form_profile,MUIA_Cycle_Active,MUIV_EveryTime,WF_PROFILE);
    notify(workspace_form_repository,MUIA_String_Contents,MUIV_EveryTime,WF_REPO);
    notify(workspace_form_window,MUIA_Window_CloseRequest,TRUE,WF_CLOSE);
    notify(workspace_form_window,MUIA_Window_InputEvent,(ULONG)"-repeat esc",WF_CLOSE);
    set(win,MUIA_Window_Sleep,TRUE);set(workspace_form_window,MUIA_Window_Open,TRUE);
    if(!value(workspace_form_window,MUIA_Window_Open)){set(win,MUIA_Window_Sleep,FALSE);message("Cannot open Workspace details.");return;}
    set(workspace_form_window,MUIA_Window_ActiveObject,workspace_form_title);
}
static void workspace_form_repo_title(void)
{
    char repo[202];const char *title,*leaf;
    if(value(workspace_form_mode,MUIA_Cycle_Active)!=0)return;
    title=(char *)value(workspace_form_title,MUIA_String_Contents);
    if(*title && strcmp(title,workspace_form_auto))return;
    if(!workspace_repository((char *)value(workspace_form_repository,MUIA_String_Contents),repo,sizeof(repo)) || !*repo)return;
    leaf=strchr(repo,'/')+1;snprintf(workspace_form_auto,sizeof(workspace_form_auto),"%s",leaf);
    set(workspace_form_title,MUIA_String_Contents,workspace_form_auto);
}
static int workspace_form_write(const char *base,const char *name,const char *value,unsigned limit)
{char path[PATH_SIZE];if(strlen(base)+strlen(name)+2>=sizeof(path))return 0;join(path,base,name);return save_text(path,value,limit);}
static void workspace_form_save(void)
{
    char repo[202],base[PATH_SIZE],target[PATH_SIZE],pending[PATH_SIZE],slug[32],path[PATH_SIZE];
    char *description=NULL,*model_json=NULL,*git_json=NULL,*old=NULL;const char *title,*model_id;
    cJSON *json=NULL,*field;struct AgentProfile *candidate=NULL;int mode,i,n,m,created=0;
    if(value(workspace_form_ok,MUIA_Disabled))return;
    mode=value(workspace_form_mode,MUIA_Cycle_Active);i=workspace_form_profile_index();
    title=(char *)value(workspace_form_title,MUIA_String_Contents);
    model_id=(char *)value(workspace_form_model,MUIA_String_Contents);
    if((workspace_child || workspace_draft) && (mode!=1 || strcmp(workspace_form_source,current) ||
        strcmp(workspace_form_parent,project) || navigation_deleted(current,0) ||
        navigation_archived(current,0) || !save_current())){
        workspace_form_notice("Return to the saved parent task and reopen this form.");return;
    }
    if(!workspace_title_valid(title)){workspace_form_notice("Enter a name (1-119 characters).");return;}
    if(!workspace_repository((char *)value(workspace_form_repository,MUIA_String_Contents),repo,sizeof(repo))) {
        workspace_form_notice("Use https://github.com/owner/repository.");return;
    }
    if(i<0){workspace_form_notice("Select an AI agent.");return;}
    candidate=malloc(sizeof(*candidate));if(!candidate)goto failed;
    *candidate=profile_live.items[i];snprintf(candidate->model,sizeof(candidate->model),"%s",model_id);
    if(!profile_valid(candidate) || (candidate->kind==PROFILE_TINY && strcmp(model_id,"tiny-2.1"))) {
        workspace_form_notice("Invalid model ID for this agent.");goto done;
    }
    description=(char *)DoMethod(workspace_form_description,MUIM_TextEditor_ExportText);
    if(!description || strlen(description)>8192){workspace_form_notice("Description must fit in 8192 bytes.");goto done;}
    if((mode==2 && navigation_reserved(workspace_form_target,0)) ||
       (mode==1 && navigation_reserved(workspace_form_source,0))) {
        workspace_form_notice("Finish this item's jobs and Shell session first.");goto done;
    }
    if(mode==1 && (navigation_deleted(workspace_form_parent,1) || navigation_archived(workspace_form_parent,1))) {
        workspace_form_notice("Restore this Workspace before adding a task.");goto done;
    }
    json=cJSON_CreateObject();if(!json)goto failed;
    cJSON_AddStringToObject(json,"profile",candidate->id);cJSON_AddStringToObject(json,"model",candidate->model);
    model_json=cJSON_PrintUnformatted(json);cJSON_Delete(json);json=NULL;if(!model_json)goto failed;
    *pending=0;
    if(mode==2) {
        if(!managed_path(workspace_form_target) || !exists(workspace_form_target))goto failed;
        strcpy(target,workspace_form_target);strcpy(base,target);
    } else {
        if(mode==1) {
            if(!managed_path(workspace_form_parent) || !exists(workspace_form_parent))goto failed;
            join(base,workspace_form_parent,"Tasks");if(!mkdir_safe(base))goto failed;
        } else strcpy(base,project_root);
        if(strlen(base)>PATH_SIZE-64)goto failed;
        workspace_slug(title,slug);
        for(n=1;n<10000;n++) {
            if(n==1)snprintf(target,sizeof(target),"%s/%s",base,slug);
            else snprintf(target,sizeof(target),"%s/%s-%d",base,slug,n);
            if(!exists(target))break;
        }
        for(m=1;m<10000;m++) {
            snprintf(pending,sizeof(pending),"%s/.new-%04d",base,m);
            if(!exists(pending))break;
        }
        if(n==10000 || m==10000 || !mkdir_safe(pending))goto failed;
        created=1;strcpy(base,pending);
        if((mode==1 || !*repo) && !clone_sources(mode==1?workspace_form_source:template_project,base,0))goto failed;
    }
    if(workspace_child)*repo=0;
    if(*repo) {
        if(mode==2) {
            join(path,target,".host-git.json");old=read_text(path,8192);json=old?cJSON_Parse(old):NULL;free(old);old=NULL;
            if(json) {
                field=cJSON_GetObjectItem(json,"repository");
                if(!cJSON_IsString(field) || strcmp(field->valuestring,repo)) {
                    workspace_form_notice("Use a new Workspace for a different repository.");goto done;
                }
            }
        }
        if(!json) {
            char branch[80];snprintf(branch,sizeof(branch),"termic/%s",FilePart(target));
            json=cJSON_CreateObject();if(!json)goto failed;
            cJSON_AddStringToObject(json,"action",mode==0?"pull":"status");cJSON_AddStringToObject(json,"repository",repo);
            cJSON_AddStringToObject(json,"branch",branch);cJSON_AddStringToObject(json,"base","main");
            cJSON_AddStringToObject(json,"title",title);cJSON_AddStringToObject(json,"body","");
        }
        git_json=cJSON_PrintUnformatted(json);cJSON_Delete(json);json=NULL;if(!git_json)goto failed;
    } else if(mode==2) {
        join(path,target,".host-git.json");
        if(exists(path)){workspace_form_notice("Keep the repository address for this existing Git Workspace.");goto done;}
    }
    if(!workspace_form_write(base,"name.txt",title,120) ||
       !workspace_form_write(base,"task.txt",description,8192) ||
       !workspace_form_write(base,"agent-profile",candidate->id,31) ||
       !workspace_form_write(base,".agent-model.json",model_json,512) ||
       (git_json && !workspace_form_write(base,".host-git.json",git_json,8192)) ||
       (git_json && mode!=2 && !workspace_draft && !workspace_form_write(base,".host-git-request",git_json,8192)))goto failed;
    if(workspace_draft && !workspace_form_write(base,"agent-yolo","0",1))goto failed;
    if(workspace_child){
        const char *parent=agent_parent_key(project,current);
        if(agent_parent_index(parent,task_paths,task_count)<0 ||
           !workspace_form_write(base,".agent-parent",parent,PATH_SIZE-1) ||
           !workspace_form_write(base,"agent-yolo","0",1))goto failed;
    }
    if(mode!=2 && !Rename((STRPTR)pending,(STRPTR)target))goto failed;
    if(workspace_child)agent_tabs_pair(target,title);
    workspace_form_close();
    if(mode==0){scan_projects();strcpy(project,target);load_tasks();}
    else {
        if(mode==1)strcpy(project,workspace_form_parent);
        scan_tasks();navigation_expand(project,1);navigation_rebuild();
        if(mode==1){load_workspace(target);if(workspace_child)workspace_select(0);}
        else {
            workspace_heading();
            /* Editing metadata must not reset the selected source/cursor. */
            if(!strcmp(current,target)) {
                join(path,target,"task.txt");content(prompt,path,"");profiles_picker_refresh();
            }
        }
    }
    flow_changed();
    message(mode==2?"Details saved.":mode==1?"Task created. Press Shift F1 to start the agent.":
            "Workspace created. Press Shift F1 to start the agent.");
    /* Uses the existing A314 queue. This prepares a Pi clone, never pushes or
     * runs the new task. Offline failures are visible and retryable via Git. */
    if(git_json && mode!=2 && !workspace_draft)launch("--host-git",0);
    goto done;
failed:
    workspace_form_notice(created?"Save failed. Partial .new drawer retained; retry creates a fresh drawer.":"Cannot save all details. Check disk space; retry to finish saving.");
done:
    free(candidate);free(description);free(model_json);free(git_json);free(old);cJSON_Delete(json);
}
static void workspace_form_event(ULONG id)
{
    if(id==WF_OPEN){workspace_form_open(0,NULL);return;}
    if(id==WF_EDIT){workspace_form_open(2,NULL);return;}
    if(id==WF_ROW_ADD){if(*navigation_add_parent)workspace_form_open(1,navigation_add_parent);*navigation_add_parent=0;return;}
    if(!workspace_form_window || !value(workspace_form_window,MUIA_Window_Open) || workspace_form_loading)return;
    if(id==WF_CLOSE)workspace_form_close();
    else if(id==WF_MODE)workspace_form_load();
    else if(id==WF_PROFILE)workspace_form_model_default();
    else if(id==WF_REPO)workspace_form_repo_title();
    else if(id==WF_SAVE)workspace_form_save();
}
