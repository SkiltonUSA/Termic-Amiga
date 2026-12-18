/* A314 shared-filesystem transport. No SSH, host proxy, or shell interpolation.
 * The owning TermicJob port and .busy remain until a Pi completion receipt. */
#ifndef TERMIC_PI_JOBS_H
#define TERMIC_PI_JOBS_H
#include "pi_reply.h"
#include "settings_exchange.h"
#include "pi_git_config.h"
#include "pi_transfer.h"
/* Keep a hit for another repository out of this editor's diagnostics. */
static void pi_group_lines(const char *text)
{
    while(*text){
        const char *end=strchr(text,'\n');
        if(!end)end=text+strlen(text);
        if(text!=end){fputs("[Group] ",stdout);fwrite(text,1,end-text,stdout);}
        putchar('\n');
        text=*end?end+1:end;
    }
}
static int pi_run(const char *request_file,int git_request)
{
    char *root=NULL,*raw=NULL,*listing=NULL,*name,*next,*body,*wire=NULL;
    char workspace[384],id[32],path[512],pending[512],response[512],cancel[512],progress[512];
    cJSON *input=NULL,*job=NULL,*files=NULL,*reply=NULL,*field;BPTR lock;const char *rust_operation=NULL;
    struct DateStamp stamp;unsigned long seconds;unsigned count=0,total=0,ticks=0;unsigned long progress_end=0;
    int result=20,stopping=0,announced=0,attempt,alive=0,transfer=0,git_review=0,navigation=0,index_search=0,live_checks=0,groups=0,mirror=0,settings=0,is_settings=0,plans=0,rust=0,is_rust=0;double heartbeat=0;
    if(git_request && !pit_recover()){puts("Resolve the pending Pi import before another Git operation.");goto done;}
    root=read_preference("pi-root.txt",384);
    if(!root){root=malloc(32);if(root)strcpy(root,"PI0:Termic/jobs");}
    if(!root || !*root || strlen(root)>383)goto done;
    while(*root && (root[strlen(root)-1]=='\n' || root[strlen(root)-1]=='\r'))root[strlen(root)-1]=0;
    snprintf(path,sizeof(path),"%s/ready.json",root);
    /* Locking a missing volume would summon a Workbench requester. Suppress it
     * for this optional service, restoring the worker's process field below. */
    lock=Lock((STRPTR)path,ACCESS_READ);
    if(!lock){puts("Pi/A314 worker unavailable. Check the PI0: share and start its Termic worker.");goto done;}
    UnLock(lock);
    /* A314 filesystem dates follow the Pi, while an Amiga without a battery
     * may boot in 1978. Observe a changing heartbeat instead of comparing
     * clocks; an abandoned ready.json must not admit new work. */
    for(attempt=0;attempt<12;attempt++) {
        raw=read_text(path,512);reply=raw?cJSON_Parse(raw):NULL;free(raw);raw=NULL;
        field=reply?cJSON_GetObjectItem(reply,"protocol"):NULL;
        if(!cJSON_IsNumber(field) || field->valuedouble!=1){cJSON_Delete(reply);reply=NULL;break;}
        field=cJSON_GetObjectItem(reply,"git_transfer");transfer=cJSON_IsNumber(field) && field->valueint==1;
        field=cJSON_GetObjectItem(reply,"git_review");git_review=cJSON_IsNumber(field) && field->valueint==1;
        field=cJSON_GetObjectItem(reply,"navigation");navigation=cJSON_IsNumber(field) && field->valueint==1;
        field=cJSON_GetObjectItem(reply,"index_search");index_search=cJSON_IsNumber(field) && field->valueint==1;
        field=cJSON_GetObjectItem(reply,"live_checks");live_checks=cJSON_IsNumber(field) && field->valueint==1;
        field=cJSON_GetObjectItem(reply,"settings");settings=cJSON_IsNumber(field) && field->valueint==1;
        field=cJSON_GetObjectItem(reply,"mirror");mirror=cJSON_IsNumber(field) && field->valueint==1;
        field=cJSON_GetObjectItem(reply,"groups");groups=cJSON_IsNumber(field) && field->valueint==1;
        field=cJSON_GetObjectItem(reply,"plans");plans=cJSON_IsNumber(field) && field->valueint==1;
        field=cJSON_GetObjectItem(reply,"rust");rust=cJSON_IsNumber(field) && field->valueint==1;
        field=cJSON_GetObjectItem(reply,"time");
        if(cJSON_IsNumber(field) && field->valuedouble>0) {
            if(attempt && field->valuedouble!=heartbeat)alive=1;
            heartbeat=field->valuedouble;
        }
        cJSON_Delete(reply);reply=NULL;
        if(alive || cancel_requested())break;
        Delay(25);
    }
    if(!alive){puts("Pi heartbeat is not advancing. Check A314 and restart its worker.");goto done;}
    DateStamp(&stamp);
    raw=read_text(request_file,8192);input=raw?cJSON_Parse(raw):NULL;free(raw);raw=NULL;
    if(!cJSON_IsObject(input)){puts("Cannot read Pi job settings.");goto done;}
    lock=Lock((STRPTR)"",ACCESS_READ);if(!lock)goto done;
    if(!NameFromLock(lock,workspace,sizeof(workspace))){UnLock(lock);goto done;}UnLock(lock);
    seconds=(unsigned long)stamp.ds_Days*86400UL+(unsigned long)stamp.ds_Minute*60UL+stamp.ds_Tick/TICKS_PER_SECOND;
    sprintf(id,"%08lx-%08lx-%04lx",(unsigned long)FindTask(NULL),seconds,(unsigned long)(stamp.ds_Tick%TICKS_PER_SECOND));
    snprintf(path,sizeof(path),"%s/%s.req",root,id);
    snprintf(pending,sizeof(pending),"%s/%s.tmp",root,id);
    snprintf(response,sizeof(response),"%s/%s.res",root,id);
    snprintf(cancel,sizeof(cancel),"%s/%s.cancel",root,id);
    snprintf(progress,sizeof(progress),"%s/%s.prog",root,id);
    lock=Lock((STRPTR)path,ACCESS_READ);if(lock){UnLock(lock);puts("Pi job ID collision; retry.");goto done;}
    if(IoErr()!=ERROR_OBJECT_NOT_FOUND)goto done;
    lock=Lock((STRPTR)response,ACCESS_READ);if(lock){UnLock(lock);puts("Pi receipt ID collision; retry.");goto done;}
    if(IoErr()!=ERROR_OBJECT_NOT_FOUND)goto done;
    job=cJSON_CreateObject();files=cJSON_CreateObject();if(!job || !files)goto done;
    cJSON_AddNumberToObject(job,"protocol",1);cJSON_AddStringToObject(job,"id",id);
    field=cJSON_GetObjectItem(input,"action");
    if(!cJSON_IsString(field)){puts("Pi job action missing.");goto done;}
    cJSON_AddStringToObject(job,"action",git_request?"git":field->valuestring);
    if(git_request && pi_git_review(field->valuestring) && !git_review){puts("Update the Pi worker: Git review capability is required.");goto done;}
    if(!git_request && !strcmp(field->valuestring,"navigate") && !navigation){puts("Update the Pi worker and index the task before using symbol navigation.");goto done;}
    is_settings=!git_request && !strcmp(field->valuestring,"settings");
    /* Settings are profile-wide. Keep task paths out of the shared queue. */
    cJSON_AddStringToObject(job,"workspace",is_settings?"TermicUI":workspace);
    if(is_settings){
        cJSON *opts=cJSON_GetObjectItem(input,"options");
        if(!settings){puts("Update the Pi worker for UI settings sync.");goto done;}
        if(!ui_matches(opts,ui_field(opts,"scope"))){puts("Settings profile mismatch.");goto done;}
    }
    if(!git_request && !mirror && !strcmp(field->valuestring,"mirror")){
        puts("Update the Pi worker to use Live mirror.");goto done;
    }
    if(!git_request && !groups && !strcmp(field->valuestring,"group")){
        puts("Update the Pi worker before requesting repository group reports.");goto done;
    }
    if(!git_request && !plans && !strncmp(field->valuestring,"plan-",5)){
        puts("Update the Pi worker to enable background checks.");goto done;
    }
    if(!git_request) {
        const char *mode=cJSON_GetStringValue(cJSON_GetObjectItem(cJSON_GetObjectItem(input,"options"),"mode"));
        if(!live_checks && mode && (!strcmp(mode,"git-python") || !strcmp(mode,"git-status"))){
            puts("Update the Pi worker before using live checkout checks.");goto done;
        }
        if(!index_search && (!strcmp(field->valuestring,"index-search") || (mode && !strcmp(mode,"python")))){
            puts("Update the Pi worker to use Index + search or Python checks.");goto done;
        }
    }
    is_rust=!git_request && !strcmp(field->valuestring,"rust");
    if(is_rust && !rust){puts("Update the Pi worker: Rust capability is required.");goto done;}
    if(is_rust) {
        rust_operation=cJSON_GetStringValue(cJSON_GetObjectItem(cJSON_GetObjectItem(input,"options"),"operation"));
        if(!rust_operation || (strcmp(rust_operation,"status") && strcmp(rust_operation,"build") &&
           strcmp(rust_operation,"test") && strcmp(rust_operation,"run"))) {puts("Invalid Pi Rust operation.");goto done;}
    }
    if((git_request && pi_git_snapshot(field->valuestring)) || (!git_request && (!strcmp(field->valuestring,"index") || !strcmp(field->valuestring,"index-search"))) ||
       (is_rust && strcmp(rust_operation,"status"))) {
        listing=list_project_sources();if(!listing)goto done;
        name=listing;
        while(*name) {
            next=strchr(name,'\n');if(next)*next++=0;
            if(*name) {
                if(++count>128 || !project_source_allowed(name)){puts("Pi snapshot contains too many or unsupported sources.");goto done;}
                body=read_text(name,SOURCE_LIMIT);if(!body)goto done;
                total+=strlen(body);if(total>262144){free(body);puts("Pi source snapshot exceeds 256 KiB.");goto done;}
                if(!cJSON_AddStringToObject(files,name,body)){free(body);goto done;}free(body);
            }
            if(!next)break;name=next;
        }
    }
    if(git_request) {
        cJSON *repo=cJSON_GetObjectItem(input,"repository"),*branch=cJSON_GetObjectItem(input,"branch"),*baseline;
        if(!transfer){puts("Update the Pi worker: safe source transfer capability is required.");goto done;}
        if(!cJSON_IsString(repo) || !cJSON_IsString(branch))goto done;
        if(pi_git_snapshot(field->valuestring)) {
            baseline=pit_baseline(repo->valuestring,branch->valuestring,0);if(!baseline)goto done;
            cJSON_AddItemToObject(job,"baseline",baseline);
        }
        cJSON_AddItemToObject(job,"options",input);input=NULL;
    }
    else {
        field=cJSON_DetachItemFromObject(input,"options");
        if(!cJSON_IsObject(field)){cJSON_Delete(field);goto done;}
        cJSON_AddItemToObject(job,"options",field);
    }
    cJSON_AddItemToObject(job,"files",files);files=NULL;
    wire=cJSON_PrintUnformatted(job);if(!wire || !save_text(pending,wire,2097152))goto done;
    if(!Rename((STRPTR)pending,(STRPTR)path)){DeleteFile((STRPTR)pending);goto done;}
    printf("Pi/A314 job %s queued. This operation runs on the Pi.\n",id);fflush(stdout);
    for(;;) {
        raw=read_text(response,PI_TRANSFER_LIMIT);
        if(raw) {
            reply=cJSON_Parse(raw);free(raw);raw=NULL;
            {int rc=pi_reply(reply,id,&body);
             if(rc>=0) {
                result=stopping?20:rc;
                if(!result && is_settings){
                    cJSON *opts=cJSON_GetObjectItem(job,"options");
                    if(!ui_record(opts,body)){puts("Cannot confirm sync. Fetch again to check Pi settings.");result=20;}
                    else puts(!strcmp(ui_field(opts,"operation"),"fetch")?
                        "Fetched. Reopen Application profiles to review and apply.":"Settings saved to Git on the Pi.");
                }
                else if(!strcmp(cJSON_GetObjectItem(job,"action")->valuestring,"group")){
                    cJSON *opts=cJSON_GetObjectItem(job,"options"),*snapshot=cJSON_GetObjectItem(reply,"dashboard");
                    const char *mode=ui_field(opts,"mode");
                    if(!result && mode && !strcmp(mode,"github") &&
                       (!cJSON_Compare(cJSON_GetObjectItem(snapshot,"members"),cJSON_GetObjectItem(opts,"members"),1) ||
                        !cJSON_IsArray(cJSON_GetObjectItem(snapshot,"rows")) || !pit_save(".group-review",snapshot))){
                        puts("Dashboard not updated. Check the Pi worker and local storage.");result=20;
                    }else pi_group_lines(body);
                }
                else printf("%s%s\n",is_rust?"[Pi completion]\n":"",body);
                if(is_rust)save_text(".command.log",body,65536);
                if(!result && git_request) {
                    cJSON *options=cJSON_GetObjectItem(job,"options"),*repo=cJSON_GetObjectItem(options,"repository"),
                        *branch=cJSON_GetObjectItem(options,"branch"),*operation=cJSON_GetObjectItem(options,"action"),
                        *remote_repo=cJSON_GetObjectItem(reply,"repository"),*remote_branch=cJSON_GetObjectItem(reply,"branch"),
                        *payload=cJSON_GetObjectItem(reply,!strcmp(operation->valuestring,"pull")?"transfer":"baseline");
                    cJSON *rows=cJSON_GetObjectItem(reply,"review_rows");
                    if(cJSON_IsArray(rows)) {
                        cJSON *saved=cJSON_CreateObject();
                        cJSON_AddStringToObject(saved,"repository",repo->valuestring);
                        cJSON_AddStringToObject(saved,"branch",branch->valuestring);
                        cJSON_AddItemToObject(saved,"rows",cJSON_DetachItemFromObject(reply,"review_rows"));
                        if(!pit_save(".host-git-review",saved))puts("Could not save Git review list.");
                        else puts("Open Git > Review / GitHub to select results.");
                        cJSON_Delete(saved);
                    } else if(strcmp(operation->valuestring,"issue") && strcmp(operation->valuestring,"pull-review"))
                        DeleteFile((STRPTR)".host-git-review");
                    if(!strcmp(operation->valuestring,"pull") || pi_git_snapshot(operation->valuestring)) {
                        if(!cJSON_IsString(remote_repo) || !cJSON_IsString(remote_branch) ||
                           strcmp(repo->valuestring,remote_repo->valuestring) || strcmp(branch->valuestring,remote_branch->valuestring) || !pit_map(payload,0))result=20;
                        else if(!strcmp(operation->valuestring,"pull"))result=pit_import(payload,repo->valuestring,branch->valuestring)?0:20;
                        else {
                            cJSON *saved=cJSON_CreateObject();
                            cJSON_AddStringToObject(saved,"repository",repo->valuestring);cJSON_AddStringToObject(saved,"branch",branch->valuestring);
                            cJSON_AddItemToObject(saved,"files",cJSON_Duplicate(payload,1));
                            result=pit_save(".pi-baseline.json",saved)?0:20;cJSON_Delete(saved);
                        }
                        if(result)puts("Pi operation finished, but Amiga import/baseline was not completed. Review the activity before retrying.");
                    }
                }
                DeleteFile((STRPTR)path);DeleteFile((STRPTR)cancel);DeleteFile((STRPTR)progress);break;
             }}
            cJSON_Delete(reply);reply=NULL;
        }
        if(is_rust && ticks%4==0) {
            cJSON *notice,*identity,*start,*end,*text,*protocol;
            raw=read_text(progress,65536);notice=raw?cJSON_Parse(raw):NULL;free(raw);raw=NULL;
            identity=cJSON_GetObjectItem(notice,"id");start=cJSON_GetObjectItem(notice,"start");
            end=cJSON_GetObjectItem(notice,"end");text=cJSON_GetObjectItem(notice,"text");protocol=cJSON_GetObjectItem(notice,"protocol");
            if(cJSON_IsNumber(protocol) && protocol->valueint==1 && cJSON_IsString(identity) && !strcmp(identity->valuestring,id) &&
               cJSON_IsNumber(start) && cJSON_IsNumber(end) && start->valuedouble>=0 && end->valuedouble>start->valuedouble &&
               end->valuedouble<=2097152 && end->valuedouble>progress_end && cJSON_IsString(text)) {
                if(start->valuedouble>progress_end)puts("[Earlier Pi progress omitted; full bounded output follows on completion.]");
                pi_console_text(text->valuestring);fputs(text->valuestring,stdout);fflush(stdout);progress_end=(unsigned long)end->valuedouble;
            }
            cJSON_Delete(notice);
        }
        if(cancel_requested() || ticks>=18000)stopping=1;
        if(stopping && !announced) {
            if(save_text(cancel,"cancel\n",16)) {
                puts("Pi stop requested. Waiting for confirmation; the task remains reserved until the Pi has stopped.");announced=1;
            }
        }
        if(ticks && ticks%300==0){puts("Waiting for Pi/A314 completion...");fflush(stdout);}
        Delay(25);ticks++;
    }
done:
    free(root);free(raw);free(wire);free(listing);
    cJSON_Delete(input);cJSON_Delete(job);cJSON_Delete(files);cJSON_Delete(reply);
    return result;
}
static int run_pi_job(const char *path,int git_request)
{
    struct Process *process=(struct Process *)FindTask(NULL);APTR old=process->pr_WindowPtr;int result;
    process->pr_WindowPtr=(APTR)-1;result=pi_run(path,git_request);process->pr_WindowPtr=old;return result;
}
static int run_pi_rust(const char *operation)
{
    char request[128];
    save_text(".command.log","Pi Rust could not start. Check the task activity and Pi worker.\n",128);
    snprintf(request,sizeof(request),"{\"action\":\"rust\",\"options\":{\"operation\":\"%s\"}}",operation);
    if(!save_text(".pi-rust-request",request,128))return 20;
    return run_pi_job(".pi-rust-request",0);
}
static int run_pi_git_action(const char *action)
{
    char *raw=read_text(".host-git.json",8192),*override=NULL,*wire=NULL;
    const char *operation=pi_git_action(action);cJSON *config=raw?cJSON_Parse(raw):NULL;
    int result=20;free(raw);
    if(!operation || !cJSON_IsObject(config)) {
        puts("Open Git branches and worktrees, enter the Pi repository and task branch, then run Worktree status first.");
        cJSON_Delete(config);return 20;
    }
    cJSON_DeleteItemFromObject(config,"action");cJSON_AddStringToObject(config,"action",operation);
    if(!strcmp(action,"--branch") || !strcmp(action,"--checkout")) {
        override=read_text("branch.txt",80);
        if(!override || !*override)goto done;
        cJSON_DeleteItemFromObject(config,"branch");cJSON_AddStringToObject(config,"branch",override);
    } else if(!strcmp(action,"--commit")) {
        override=read_text("commit.txt",256);
        if(!override || !*override)goto done;
        cJSON_DeleteItemFromObject(config,"title");cJSON_AddStringToObject(config,"title",override);
    }
    wire=cJSON_PrintUnformatted(config);
    if(wire && save_text(".host-git-request",wire,8192)) {
        result=run_pi_job(".host-git-request",1);
        if(!result && !save_text(".host-git.json",wire,8192)) {
            puts("Pi operation completed, but task Git settings could not be saved. Reopen Git and check the branch.");result=20;
        }
    }
done:
    free(override);free(wire);cJSON_Delete(config);
    return result;
}
#endif
