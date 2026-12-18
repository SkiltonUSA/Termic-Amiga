enum { PI_REFRESH_SEARCH=6980, PI_DEFINITION, PI_REFERENCES, PI_C_DEFINITION, PI_CHECK_PYTHON, PI_PLAN, PI_REPORT, PI_HALT, PI_MODE_CHANGE };
enum {GT_CLOSE=5501,GT_LIST,GT_BRANCH,GT_CHECKOUT,GT_STATUS,GT_SYNC,GT_PR,GT_DIFF,GT_FETCH,GT_MERGE,GT_ABORT,GT_REMOTES,GT_PI,PI_CLOSE,PI_STATUS,PI_INDEX,PI_SEARCH,PI_DOWNLOAD,PI_EXTRACT,PI_GITHUB,PI_CONSOLE,GT_PULL,GT_PUSH,GT_MERGE_PR,GT_UPSTREAM,PR_OPEN,PR_CREATE,PR_STATUS,PR_BUILD,PR_TEST,PR_RUN,PR_CLOSE,GR_OPEN,GR_RUN,GR_PICK,GR_TASK,GR_FIELDS,GR_SELECTION,GR_CLOSE};
static Object *git_window,*git_branch,*git_repo,*git_upstream,*git_base,*git_title,*git_body,*git_note;
static char git_root[PATH_SIZE];
static int git_review_build_window(void);
static void git_review_event(ULONG id);
static int pi_build_window(void);
static void pi_event(ULONG id);
static int rust_build_window(void);
static void rust_event(ULONG id);
static int git_build_window(void)
{
    git_window=ResponsiveWindowObject,MUIA_Window_Title,"Termic: Git branches and worktrees",
        MUIA_Window_ID,MAKE_ID('T','G','I','T'),MUIA_Window_Width,780,MUIA_Window_Height,420,
        WindowContents,VGroup,Child,git_note=label("Git and GitHub run on the Pi over A314"),
        Child,ColGroup(2),Child,label("Task branch"),Child,git_branch=entry(81),
        Child,label("GitHub owner/repository"),Child,git_repo=entry(202),
        Child,label("Optional upstream owner/repository"),Child,git_upstream=entry(202),
        Child,label("Base branch"),Child,git_base=entry(81),
        Child,label("Commit / PR title"),Child,git_title=entry(201),End,
        Child,label("Pull request description"),Child,editor(&git_body,0),
        Child,label("Pi task branches"),Child,HGroup,Child,button("List branches",GT_LIST),
        Child,button("Create from base",GT_BRANCH),Child,button("Switch branch",GT_CHECKOUT),End,
        Child,HGroup,Child,button("Diff",GT_DIFF),Child,button("Fetch",GT_FETCH),Child,button("Remotes",GT_REMOTES),Child,button("Set upstream",GT_UPSTREAM),End,
        Child,HGroup,Child,button("Pull sources",GT_PULL),Child,button("Merge base",GT_MERGE),Child,button("Abort merge",GT_ABORT),End,
        Child,HGroup,Child,button("Push branch",GT_PUSH),Child,button("Merge PR",GT_MERGE_PR),End,
        Child,label("Pi over A314 (Git and gh run on the Pi)"),Child,HGroup,
        Child,button("Worktree status",GT_STATUS),Child,button("Sync and commit",GT_SYNC),
        Child,button("Create PR",GT_PR),Child,button("Review / GitHub",GR_OPEN),Child,button("Pi utilities",GT_PI),Child,button("Close",GT_CLOSE),End,End,End;
    if(!git_window)return 0;DoMethod(app,OM_ADDMEMBER,git_window);
    notify(git_window,MUIA_Window_CloseRequest,TRUE,GT_CLOSE);return pi_build_window() && git_review_build_window();
}
static void git_event(ULONG id)
{
    char path[PATH_SIZE],*text,*body;const char *branch;cJSON *config,*field;
    if(id>=GR_OPEN && id<=GR_CLOSE){git_review_event(id);return;}
    if(id>=PR_OPEN && id<=PR_CLOSE){rust_event(id);return;}
    if(id>=GT_PI && id<=PI_CONSOLE){pi_event(id);return;}
    if(id==GT_OPEN) {
        if(!save_current())return;strcpy(git_root,current);join(path,current,".host-git.json");
        text=read_text(path,8192);config=text?cJSON_Parse(text):NULL;free(text);
        field=config?cJSON_GetObjectItem(config,"repository"):NULL;
        set(git_repo,MUIA_String_Contents,cJSON_IsString(field)?field->valuestring:"");
        field=config?cJSON_GetObjectItem(config,"upstream"):NULL;
        set(git_upstream,MUIA_String_Contents,cJSON_IsString(field)?field->valuestring:"");
        field=config?cJSON_GetObjectItem(config,"branch"):NULL;
        set(git_branch,MUIA_String_Contents,cJSON_IsString(field)?field->valuestring:"termic/task");
        field=config?cJSON_GetObjectItem(config,"base"):NULL;
        set(git_base,MUIA_String_Contents,cJSON_IsString(field)?field->valuestring:"main");
        field=config?cJSON_GetObjectItem(config,"title"):NULL;
        set(git_title,MUIA_String_Contents,cJSON_IsString(field)?field->valuestring:"");
        field=config?cJSON_GetObjectItem(config,"body"):NULL;
        set(git_body,MUIA_TextEditor_Contents,cJSON_IsString(field)?field->valuestring:"");
        cJSON_Delete(config);set(git_window,MUIA_Window_Open,TRUE);return;
    }
    if(id==GT_CLOSE){set(git_window,MUIA_Window_Open,FALSE);return;}
    if(strcmp(git_root,current) || busy(current) || !save_current()) {
        set(git_note,MUIA_Text_Contents,"Return to this idle task, then reopen Git before starting an operation.");return;
    }
    branch=(char *)value(git_branch,MUIA_String_Contents);
    if(id==GT_MERGE && !__termic_mui_request(MUIMasterBase,app,git_window,0,"Merge base on Pi","_Merge|_Cancel",
        "Fetch the selected remote and merge its base branch into the Pi task branch?\nConflicts stay on the Pi for review. Amiga sources are unchanged.",NULL))return;
    if(id==GT_ABORT && !__termic_mui_request(MUIMasterBase,app,git_window,0,"Abort Pi merge","_Abort merge|_Cancel",
        "Abort the in-progress Pi merge?\nThis discards conflict-resolution edits from that merge.",NULL))return;
    if(id==GT_PR && !__termic_mui_request(MUIMasterBase,app,git_window,0,"Create pull request","_Create PR|_Cancel",
        "Sync task sources to the Pi worktree, commit them,\npush this branch to GitHub and create a pull request?",NULL))return;
    if(id==GT_UPSTREAM && !__termic_mui_request(MUIMasterBase,app,git_window,0,"Set upstream","_Set upstream|_Cancel",
        "Set the Pi checkout upstream remote to the entered GitHub repository?\nThe origin and push destination stay unchanged.",NULL))return;
    if(id==GT_PUSH && !__termic_mui_request(MUIMasterBase,app,git_window,0,"Push task branch","_Push|_Cancel",
        "Publish the committed Pi task branch to GitHub?\nUncommitted Amiga edits are not included.",NULL))return;
    if(id==GT_MERGE_PR && !__termic_mui_request(MUIMasterBase,app,git_window,0,"Merge pull request","_Merge PR|_Cancel",
        "Merge this task's reviewed pull request into its GitHub base branch?\nThe PR must match the current Pi commit. GitHub rules apply.",NULL))return;
    if(id==GT_PULL && !__termic_mui_request(MUIMasterBase,app,git_window,0,"Import Pi sources","_Import|_Cancel",
        "Copy supported editable sources from the Pi task branch to this task?\nConflicting edits stop the import. Recovery copies are retained.",NULL))return;
    body=(char *)DoMethod(git_body,MUIM_TextEditor_ExportText);if(!body)return;
    config=cJSON_CreateObject();if(!config){FreeVec(body);return;}
    cJSON_AddStringToObject(config,"action",id==GT_PR?"pr":id==GT_SYNC?"sync":id==GT_LIST?"branches":
        id==GT_BRANCH?"create":id==GT_CHECKOUT?"checkout":id==GT_DIFF?"diff":id==GT_FETCH?"fetch":
        id==GT_UPSTREAM?"set-upstream":id==GT_PULL?"pull":id==GT_PUSH?"push":id==GT_MERGE_PR?"merge-pr":id==GT_MERGE?"merge-base":id==GT_ABORT?"abort-merge":id==GT_REMOTES?"remotes":"status");
    cJSON_AddStringToObject(config,"repository",(char *)value(git_repo,MUIA_String_Contents));
    cJSON_AddStringToObject(config,"upstream",(char *)value(git_upstream,MUIA_String_Contents));
    cJSON_AddStringToObject(config,"branch",branch);
    cJSON_AddStringToObject(config,"base",(char *)value(git_base,MUIA_String_Contents));
    cJSON_AddStringToObject(config,"title",(char *)value(git_title,MUIA_String_Contents));
    cJSON_AddStringToObject(config,"body",body);FreeVec(body);
    text=cJSON_PrintUnformatted(config);cJSON_Delete(config);if(!text)return;
    join(path,current,".host-git.json");
    if(save_text(path,text,8192)) {
        join(path,current,".host-git-request");
        if(save_text(path,text,8192)) {set(git_window,MUIA_Window_Open,FALSE);launch("--host-git",0);}
    }
    free(text);
}

static Object *pi_window,*pi_query,*pi_url,*pi_sha,*pi_name;
static char pi_root[PATH_SIZE];
static Object *pi_interval,*pi_mode,*pi_once,*pi_refresh,*pi_schedule,*pi_hint;
enum { PI_MODE_PYTHON=5, PI_MODE_CLANG, PI_MODE_CHECKOUT, PI_MODE_LIVE_PYTHON };
static const char *pi_intervals[]={"5 min","Hourly","Daily",NULL};
static const char *pi_modes[]={"Text","Definition","References","Outline","Name prefix","Python check","C symbols (clangd)","Git status (live)","Python (live)",NULL};
static const char *pi_mode_ids[]={"text","definition","references","outline","prefix","python","clangd","git-status","git-python"};
static int pi_live_mode(ULONG mode)
{return mode==PI_MODE_CHECKOUT || mode==PI_MODE_LIVE_PYTHON;}
static void pi_mode_changed(void)
{
    ULONG mode=value(pi_mode,MUIA_Cycle_Active);
    int checkout=pi_live_mode(mode),is_clang=mode==PI_MODE_CLANG;
    set(pi_once,MUIA_Text_Contents,checkout?"Check now":is_clang?"Look up":mode==PI_MODE_PYTHON?"Check syntax":"Search");
    set(pi_query,MUIA_Disabled,checkout || mode==PI_MODE_PYTHON);
    set(pi_refresh,MUIA_Disabled,checkout);
    set(pi_schedule,MUIA_Disabled,is_clang);
    set(pi_interval,MUIA_Disabled,is_clang);
    set(pi_hint,MUIA_Text_Contents,mode==PI_MODE_LIVE_PYTHON?
        "Checks tracked Python files on the Pi, including uncommitted edits.":
        checkout?"Reads the live Pi checkout. No upload, network or commit.":
        is_clang?"Enter file.c for symbols or file.c:line:column for a definition.":
        mode==PI_MODE_PYTHON?"Checks Python syntax in saved files without executing them.":
        "Search reuses the Pi index. Index + search uploads saved sources.");
}
static int pi_build_window(void)
{
    pi_window=ResponsiveWindowObject,MUIA_Window_Title,"Termic: Pi / A314 jobs",
        MUIA_Window_ID,MAKE_ID('T','P','I','J'),MUIA_Window_Width,680,MUIA_Window_Height,400,
        WindowContents,VGroup,
        Child,label("Jobs run on the Pi. Results appear in this task's activity."),
        Child,HGroup,Child,button("Pi status",PI_STATUS),Child,button("Index task",PI_INDEX),Child,button("Pi console",PI_CONSOLE),End,
        Child,HGroup,Child,button("Check GitHub login",PI_GITHUB),Child,button("Pi Rust...",PR_OPEN),Child,button("A314 Network...",AN_OPEN),End,
        Child,ColGroup(2),Child,label("File or query"),Child,pi_query=entry(257),End,
        Child,HGroup,Child,pi_mode=cycle(pi_modes),Child,pi_once=button("Search",PI_SEARCH),Child,pi_refresh=button("Index + search",PI_REFRESH_SEARCH),End,
        Child,pi_hint=elastic_label(""),
        Child,HGroup,Child,pi_interval=cycle(pi_intervals),Child,pi_schedule=button("Schedule check",PI_PLAN),
        Child,button("Report",PI_REPORT),Child,button("Stop check",PI_HALT),End,
        Child,ColGroup(2),Child,label("HTTPS download URL"),Child,pi_url=entry(2049),
        Child,label("Published SHA256"),Child,pi_sha=entry(65),
        Child,label("Archive filename"),Child,pi_name=entry(31),End,
        Child,label("Downloads and ZIP/tar extraction stay on the Pi for review."),
        Child,HGroup,Child,button("Download",PI_DOWNLOAD),Child,button("Extract",PI_EXTRACT),
        Child,button("Close",PI_CLOSE),End,Child,RectangleObject,End,End,End;
    if(!pi_window)return 0;DoMethod(app,OM_ADDMEMBER,pi_window);
    notify(pi_mode,MUIA_Cycle_Active,MUIV_EveryTime,PI_MODE_CHANGE);
    pi_mode_changed();
    set(pi_interval,MUIA_ShortHelp,"Replace this task's check. Live modes read the current Pi checkout. Other checks use the last index.");
    notify(pi_query,MUIA_String_Acknowledge,MUIV_EveryTime,PI_SEARCH);
    set(pi_query,MUIA_ShortHelp,"Return uses the last index. Index + search sends saved sources. For clangd enter file.c or file.c:line:column.");
    notify(pi_window,MUIA_Window_CloseRequest,TRUE,PI_CLOSE);return rust_build_window();
}
static void pi_event(ULONG id)
{
    cJSON *job,*options;char *text,path[PATH_SIZE];
    if(id==PI_MODE_CHANGE){pi_mode_changed();return;}
    if(id==PI_CONSOLE) {
        BPTR input=Open((STRPTR)"NIL:",MODE_OLDFILE),output=Open((STRPTR)"NIL:",MODE_NEWFILE);
        if(!input || !output){if(input)Close(input);if(output)Close(output);return;}
        if(SystemTags((STRPTR)"NewShell \"CON:40/70/820/320/Termic Pi console/CLOSE\" FROM Termic:PiConsole",
           SYS_Input,input,SYS_Output,output,SYS_Asynch,TRUE,TAG_DONE)==-1) {
            Close(input);Close(output);message("Cannot open Pi console.");
        }
        return;
    }
    if(id==GT_PI) {
        if(!save_current())return;strcpy(pi_root,current);
        set(pi_window,MUIA_Window_Open,TRUE);return;
    }
    if(id==PI_CLOSE){set(pi_window,MUIA_Window_Open,FALSE);return;}
    if(strcmp(pi_root,current) || busy(current) || !save_current()) {
        message("Return to the idle task and reopen Pi utilities before starting a job.");return;
    }
    job=cJSON_CreateObject();options=cJSON_CreateObject();
    if(!job || !options){cJSON_Delete(job);cJSON_Delete(options);return;}
    cJSON_AddStringToObject(job,"action",id==PI_STATUS?"status":id==PI_GITHUB?"github-check":id==PI_INDEX?"index":id==PI_SEARCH?"search":id==PI_DOWNLOAD?"download":"extract");
    if(id==PI_REPORT || id==PI_HALT || id==PI_PLAN){
        cJSON_DeleteItemFromObject(job,"action");
        cJSON_AddStringToObject(job,"action",id==PI_PLAN?"plan-set":id==PI_HALT?"plan-stop":"plan-report");
    }
    if(id==PI_SEARCH || id==PI_REFRESH_SEARCH || id==PI_PLAN){
        int mode=value(pi_mode,MUIA_Cycle_Active);
        if(id==PI_PLAN && mode==PI_MODE_CLANG){
            cJSON_Delete(job);cJSON_Delete(options);message("C symbols run on demand. Use Outline for scheduled checks.");return;
        }
        if(id==PI_REFRESH_SEARCH && pi_live_mode(mode)){cJSON_Delete(job);cJSON_Delete(options);return;}
        if(id==PI_PLAN){
            static const int intervals[]={5,60,1440};
            cJSON_AddNumberToObject(options,"minutes",intervals[value(pi_interval,MUIA_Cycle_Active)]);
            cJSON_AddStringToObject(options,"mode",pi_mode_ids[mode]);
        }else if(id==PI_REFRESH_SEARCH || mode>0){
            cJSON_DeleteItemFromObject(job,"action");
            cJSON_AddStringToObject(job,"action",id==PI_REFRESH_SEARCH?"index-search":"navigate");
            cJSON_AddStringToObject(options,"mode",pi_mode_ids[mode]);
        }
        cJSON_AddStringToObject(options,"query",(mode==PI_MODE_PYTHON || pi_live_mode(mode))?"":(char *)value(pi_query,MUIA_String_Contents));
    }
    if(id==PI_DOWNLOAD) {
        cJSON_AddStringToObject(options,"url",(char *)value(pi_url,MUIA_String_Contents));
        cJSON_AddStringToObject(options,"sha256",(char *)value(pi_sha,MUIA_String_Contents));
    }
    if(id==PI_DOWNLOAD || id==PI_EXTRACT)cJSON_AddStringToObject(options,"name",(char *)value(pi_name,MUIA_String_Contents));
    cJSON_AddItemToObject(job,"options",options);text=cJSON_PrintUnformatted(job);cJSON_Delete(job);
    if(!text)return;join(path,current,".pi-request");
    if(save_text(path,text,8192)){set(pi_window,MUIA_Window_Open,FALSE);launch("--pi-job",(id==PI_SEARCH || id==PI_REFRESH_SEARCH)?2:0);}
    free(text);
}

/* Explicit editor commands refresh the snapshot and query it with one
 * queue entry. Nothing is sent while typing or traversing the menu. */
static void pi_editor_search(ULONG id)
{
    char name[224]="",*text;
    int found;
    if(id==PI_C_DEFINITION){
        const char *ext=strrchr(opened,'.');
        if(!source_loaded || !ext || (strcmp(ext,".c") && strcmp(ext,".h"))){
            message("Place the cursor on a C symbol in a .c or .h file.");return;
        }
        snprintf(name,sizeof(name),"%s:%lu:%lu",opened,value(source,MUIA_TextEditor_CursorY)+1UL,
                 value(source,MUIA_TextEditor_CursorX)+1UL);
    }else if(id!=PI_CHECK_PYTHON){
        if(!source_loaded){message("Open source and place the cursor on an identifier.");return;}
        text=(char *)DoMethod(source,MUIM_TextEditor_ExportText);
        if(!text)return;
        found=identifier_at(text,value(source,MUIA_TextEditor_CursorX),value(source,MUIA_TextEditor_CursorY),name);
        FreeVec(text);
        if(!found){message("Place the cursor on an identifier to search on the Pi.");return;}
    }
    strcpy(pi_root,current);
    set(pi_mode,MUIA_Cycle_Active,id==PI_DEFINITION?1:id==PI_REFERENCES?2:id==PI_C_DEFINITION?PI_MODE_CLANG:PI_MODE_PYTHON);
    set(pi_query,MUIA_String_Contents,name);
    pi_event(PI_REFRESH_SEARCH);
}

#include "rust_ui.h"

#include "git_review_ui.h"
