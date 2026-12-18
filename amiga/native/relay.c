#include "native.h"
#include "conversation.h"
#include "profiles.h"
#include "workspace.h"
#include "relay.h"
#include "vendor/cJSON.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

static const char *field(cJSON *o, const char *name)
{
    cJSON *v=cJSON_GetObjectItemCaseSensitive(o,name);
    return cJSON_IsString(v)?v->valuestring:NULL;
}
static int thread_id(const char *id)
{
    unsigned n=0;
    if(!id || !*id)return 0;
    while(*id) {if(!isxdigit((unsigned char)*id) && *id!='-')return 0;id++;n++;}
    return n<=64;
}
int relay_message(struct RelayState *s,const char *json,char **reply)
{
    cJSON *m=cJSON_Parse(json),*seq,*slot,*out;
    const char *id,*kind,*text,*name;
    char *args=NULL,*result=NULL;
    int done=0,ok=1;
    *reply=NULL;
    if(!m)return -1;
    id=field(m,"id");kind=field(m,"kind");seq=cJSON_GetObjectItemCaseSensitive(m,"seq");
    if(!id || strcmp(id,s->id) || !kind || !cJSON_IsNumber(seq) ||
       seq->valuedouble!=s->seq+1 || s->seq>=10000) {cJSON_Delete(m);return -1;}
    slot=cJSON_GetObjectItemCaseSensitive(m,"reply_slot");
    if(slot && (!cJSON_IsNumber(slot) || slot->valuedouble!=((s->seq+1)&1))) {
        cJSON_Delete(m);return -1;
    }
    s->reply_slot=slot?slot->valueint:-1;
    if(s->route_required && !s->route_ready && strcmp(kind,"done")){
        if(!strcmp(kind,"ping") && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(m,"route_control")))s->route_ready=1;
        else {s->append("Named accounts require an updated AI Proxy.\n");cJSON_Delete(m);return -1;}
    }
    if(s->advice_required && !s->advice_ready && strcmp(kind,"done")) {
        if(!strcmp(kind,"ping") && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(m,"advice_control")))s->advice_ready=1;
        else {s->append("Second opinions require an updated Mac/Windows AI Proxy.\n");cJSON_Delete(m);return -1;}
    }
    if(s->images_required && !s->images_ready && strcmp(kind,"done")) {
        if(!strcmp(kind,"ping") && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(m,"image_control")))s->images_ready=1;
        else {s->append("Images require an updated Mac/Windows AI Proxy.\n");cJSON_Delete(m);return -1;}
    }
    if(s->session_required && !s->session_ready && strcmp(kind,"done")) {
        if(!strcmp(kind,"ping") && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(m,"session_control")))s->session_ready=1;
        else {s->append("Session fork requires an updated Mac/Windows AI Proxy.\n");cJSON_Delete(m);return -1;}
    }
    if(s->effort_required && !s->effort_ready && strcmp(kind,"done")) {
        if(!strcmp(kind,"ping") && cJSON_IsTrue(cJSON_GetObjectItemCaseSensitive(m,"effort_control")))s->effort_ready=1;
        else {
            s->append("Effort requires an updated Mac/Windows AI Proxy. No model work accepted.\n");
            cJSON_Delete(m);return -1;
        }
    }
    if(!strcmp(kind,"ping")) {}
    else if(!strcmp(kind,"text")) {
        text=field(m,"text");
        if(!text || strlen(text)>8192)ok=0;
        else if(!s->append(text))ok=0;
    } else if(!strcmp(kind,"session")) {
        text=field(m,"thread");
        ok=thread_id(text) && save_text(s->session,text,64);
    } else if(!strcmp(kind,"tool")) {
        name=field(m,"name");args=cJSON_PrintUnformatted(cJSON_GetObjectItemCaseSensitive(m,"arguments"));
        if(!name || strlen(name)>40 || !args || ++s->calls>s->limit)ok=0;
        else {
            printf("Mac agent tool: %s\n",name);
            fflush(stdout);
            result=agent_tool_result(name,args,s->readonly);
            ok=result!=NULL;
            printf("Mac agent tool returned: %s\n",name);
            fflush(stdout);
        }
    } else if(!strcmp(kind,"done")) {
        text=field(m,"status");
        if(!text || (strcmp(text,"completed") && strcmp(text,"failed") && strcmp(text,"interrupted")))ok=0;
        else {
            const char *u=field(m,"usage");
            s->result=!strcmp(text,"completed")?0:20;done=1;
            if(u && strlen(u)<sizeof(s->metric) && strspn(u,"ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789 %/-.,:")==strlen(u))
                strcpy(s->metric,u);
        }
    } else ok=0;
    out=cJSON_CreateObject();
    if(out) {
        cJSON_AddStringToObject(out,"id",s->id);
        cJSON_AddNumberToObject(out,"seq",++s->seq);
        cJSON_AddBoolToObject(out,"ok",ok);
        cJSON_AddStringToObject(out,"text",result?result:ok?"OK":"Invalid relay operation or tool-call limit reached.");
        *reply=cJSON_PrintUnformatted(out);cJSON_Delete(out);
    }
    free(args);free(result);cJSON_Delete(m);
    return *reply?done:-1;
}

#if defined(__VBCC__) || defined(__amigaos__)
#include <dos/dos.h>
#include <exec/ports.h>
#include <proto/dos.h>
#include <proto/exec.h>
#ifndef TERMIC_RELAY_ROOT
#define TERMIC_RELAY_ROOT "Termic:Relay"
#endif
#define RELAY TERMIC_RELAY_ROOT "/"
#include "agent_images.h"
#include "relay_capacity.h"
/* This target's C runtime fails fopen(a/r+) on the tested filesystem.
 * Use bounded backup-and-replace writes and close after each message so the
 * GUI can read progress. A full/unreadable transcript is never truncated. */
int append_transcript(const char *text)
{
    char *old=read_text(chat_transcript(worker_chat),RESPONSE_LIMIT),*combined;
    size_t n=old?strlen(old):0,m=strlen(text);int ok;BPTR l;
    if(!old) {
        l=Lock((STRPTR)chat_transcript(worker_chat),ACCESS_READ);
        if(l) {UnLock(l);puts("Transcript is unreadable or exceeds 256 KiB.");return 0;}
        if(IoErr()!=ERROR_OBJECT_NOT_FOUND)return 0;
    }
    if(n+m>RESPONSE_LIMIT) {free(old);puts("Transcript limit is 256 KiB. Archive it before sending again.");return 0;}
    combined=malloc(n+m+1);if(!combined) {free(old);return 0;}
    if(n)memcpy(combined,old,n);memcpy(combined+n,text,m+1);
    ok=save_text(chat_transcript(worker_chat),combined,RESPONSE_LIMIT);
    free(combined);free(old);return ok;
}
static int publish(const char *path,const char *text)
{
    char temp[160];FILE *f;int ok;size_t n=strlen(text),prefix;
    const char *dot=strrchr(path,'.');
    /* Keep the longest mailbox basename below the classic 30-byte limit:
     * job.stopped.tmp would exceed it. Only this worker publishes replies. */
    prefix=dot?(size_t)(dot-path):strlen(path);
    if(prefix+5>sizeof(temp))return 0;
    memcpy(temp,path,prefix);strcpy(temp+prefix,".tmp");
    f=fopen(temp,"wb");if(!f) {printf("Cannot open relay output: %s (DOS %ld).\n",temp,(long)IoErr());return 0;}
    ok=fwrite(text,1,n,f)==n;if(fclose(f))ok=0;
    if(ok) {DeleteFile((STRPTR)path);ok=Rename((STRPTR)temp,(STRPTR)path)!=0;}
    if(!ok) {printf("Cannot publish relay output: %s (DOS %ld).\n",path,(long)IoErr());DeleteFile((STRPTR)temp);}
    return ok;
}
static int run_relay_mode(int host_git,const char *profile_id,const char *handoff_task)
{
    struct AgentProfiles *registry=calloc(1,sizeof(*registry));
    struct AgentProfile *p;struct RelayState s;
    struct MsgPort port;struct DateStamp stamp;BPTR l;
    char in[128],out[128],stopped[128],request_path[128]="",port_name[40],workspace[384],*task=NULL,*json=NULL,*previous=NULL;
    int capacity,slot,published=0;
    cJSON *request=NULL,*guides=NULL,*images=NULL,*image_files=NULL;int selected,i,owned=0,idle=0,total=0,done=0;
    memset(&s,0,sizeof(s));s.result=20;
    if(!registry)goto end;
    if(host_git) {
        p=&registry->items[0];strcpy(p->id,"host-git");p->kind=5;p->readonly=1;p->steps=129;
    } else {
        if(!profiles_load(registry) || (selected=profile_id?profile_find(registry,profile_id):profile_selected(registry))<0) {puts("Cannot load Mac relay profile.");goto end;}
        p=&registry->items[selected];if(!profile_workspace_model(p) || !profile_is_relay(p->kind)) {puts("Select a valid Mac agent profile and task model.");goto end;}
    }
    if(handoff_task && strlen(handoff_task)<=8192) {task=malloc(strlen(handoff_task)+1);if(task)strcpy(task,handoff_task);}
    else if(!handoff_task)task=host_git?read_text(".host-git-request",8192):read_task_prompt();
    if(!task || !*task) {puts("Enter task instructions first.");goto end;}
    image_files=attachments_load("");
    if(!image_files || !(images=attachments_request("",image_files))) {puts("Task images are unreadable or invalid.");goto end;}
    if(cJSON_GetArraySize(images) && p->kind!=5 && p->kind!=6){puts("Task images require Codex or Claude. Remove them or choose a supported agent.");goto end;}
    capacity=relay_capacity();
    memset(&port,0,sizeof(port));port.mp_Node.ln_Name=port_name;
    port.mp_Node.ln_Type=NT_MSGPORT;port.mp_Flags=PA_IGNORE;port.mp_SigTask=FindTask(NULL);
    Forbid();
    if(capacity>1) {
        int active=0;
        for(slot=0;slot<4;slot++){sprintf(port_name,"TermicHostSlot.%d",slot);if(FindPort((STRPTR)port_name))active++;}
        if(active<capacity && !FindPort((STRPTR)"TermicCodexRelay"))for(slot=0;slot<capacity;slot++) {
            sprintf(port_name,"TermicHostSlot.%d",slot);
            if(!FindPort((STRPTR)port_name)){AddPort(&port);owned=1;break;}
        }
    } else {
        int active=0;
        for(slot=0;slot<4;slot++){sprintf(port_name,"TermicHostSlot.%d",slot);if(FindPort((STRPTR)port_name))active=1;}
        strcpy(port_name,"TermicCodexRelay");
        if(!active && !FindPort((STRPTR)port_name)){AddPort(&port);owned=1;}
    }
    Permit();
    if(!owned) {puts("Another Mac relay task is running. Wait or stop it first.");goto end;}
    l=Lock((STRPTR)TERMIC_RELAY_ROOT,ACCESS_READ);
    if(!l)l=CreateDir((STRPTR)TERMIC_RELAY_ROOT);
    if(!l) {puts("Cannot create Termic:Relay drawer.");goto end;}UnLock(l);
    DateStamp(&stamp);
    sprintf(s.id,"%08lx-%08lx-%04lx",(unsigned long)FindTask(NULL),
        (unsigned long)stamp.ds_Days*86400UL+(unsigned long)stamp.ds_Minute*60UL+stamp.ds_Tick/TICKS_PER_SECOND,
        (unsigned long)(stamp.ds_Tick%TICKS_PER_SECOND));
    sprintf(in,RELAY "%s.in",s.id);sprintf(out,RELAY "%s.out",s.id);sprintf(stopped,RELAY "%s.stopped",s.id);
    /* Legacy proxies ignore .acc. They must never submit a named request
       through whichever default account happens to be signed in. */
    if(!host_git && *p->route)sprintf(request_path,RELAY "%s.acc",s.id);
    else if(capacity>1)sprintf(request_path,RELAY "%s.req",s.id);
    else strcpy(request_path,RELAY "request.json");
    if(capacity>1 || (!host_git && *p->route) || cJSON_GetArraySize(images)) {
        l=Lock((STRPTR)request_path,ACCESS_READ);
        if(l){UnLock(l);puts("Relay ID already exists; keep the earlier receipt and retry later.");goto end;}
        if(IoErr()!=ERROR_OBJECT_NOT_FOUND)goto end;
    }
    {char leaf[64];profile_session(p,leaf);chat_file(s.session,sizeof(s.session),"",worker_chat,leaf);}s.readonly=p->readonly;s.limit=p->steps;
    s.append=append_transcript;
    {char *heading=malloc(strlen(task)+80);int ok;
     if(!heading)goto end;sprintf(heading,"\nTask (%s via proxy):\n%s\n\n",host_git?"Git service":*p->route?p->route:profile_provider(p->kind),task);
     ok=s.append(heading);free(heading);
     if(!ok) {puts("Cannot update task transcript.");goto end;}}

    request=cJSON_CreateObject();guides=cJSON_CreateArray();
    if(!request || !guides) {puts("Not enough memory for relay request.");goto end;}
    cJSON_AddNumberToObject(request,"protocol",(capacity>1 || (!host_git && *p->route) || cJSON_GetArraySize(images))?3:host_git?2:p->kind==5?1:2);
    if(capacity>1 || (!host_git && *p->route) || cJSON_GetArraySize(images)) {
        l=Lock((STRPTR)"",ACCESS_READ);
        if(!l)goto end;
        i=NameFromLock(l,workspace,sizeof(workspace));UnLock(l);
        if(!i)goto end;
        cJSON_AddStringToObject(request,"workspace",workspace);
        cJSON_AddStringToObject(request,"profile",p->id);
    }
    if(!host_git && *p->route){
        s.route_required=1;
        cJSON_AddStringToObject(request,"route",p->route);
    }
    cJSON_AddNumberToObject(request,"chat",worker_chat);
    cJSON_AddBoolToObject(request,"reply_slots",1);
    cJSON_AddStringToObject(request,"provider",host_git?"git":profile_provider(p->kind));
    cJSON_AddStringToObject(request,"id",s.id);
    cJSON_AddStringToObject(request,"prompt",task);
    cJSON_AddStringToObject(request,"model",p->model);
    cJSON_AddStringToObject(request,"effort",profile_effort(p->effort));
    s.effort_required=p->effort!=0;
    s.advice_required=p->advice;cJSON_AddBoolToObject(request,"advice",p->advice);
    {char *instructions=profile_instructions(p,agent_instructions);
        if(!instructions)goto end;
        cJSON_AddStringToObject(request,"instructions",instructions);free(instructions);}
    cJSON_AddBoolToObject(request,"readonly",p->readonly);
    cJSON_AddNumberToObject(request,"limit",p->steps);
    cJSON_AddItemToObject(request,"tools",cJSON_Parse(agent_tools_json));
    if(p->resume)previous=read_text(s.session,64);
    cJSON_AddStringToObject(request,"thread",thread_id(previous)?previous:"");
    s.session_required=p->fork && thread_id(previous);
    cJSON_AddBoolToObject(request,"fork_session",s.session_required);
    for(i=0;i<=2;i+=2)if(project_guidance_allowed(guidance_files[i])) {
        char *g=read_text(guidance_files[i],8192);
        if(g) {cJSON *item=cJSON_CreateObject();cJSON_AddStringToObject(item,"path",guidance_files[i]);
            cJSON_AddStringToObject(item,"text",g);cJSON_AddItemToArray(guides,item);free(g);}
    }
    cJSON_AddItemToObject(request,"guidance",guides);guides=NULL;
    s.images_required=cJSON_GetArraySize(images)>0;cJSON_AddItemToObject(request,"images",images);images=NULL;
    json=cJSON_PrintUnformatted(request);
    if(!json || strlen(json)>65536 || !publish(request_path,json)) {puts("Cannot publish relay request.");goto end;}
    published=1;
    puts("Waiting for the host agent. Open Termic AI Proxy on the Mac or PC.");
    fflush(stdout);
    while(!done && total++<18000) {
        char *message,*reply=NULL;
        if(cancel_requested()) {puts("Mac relay cancelled.");break;}
        message=read_text(in,65536);
        if(message) {
            int result;DeleteFile((STRPTR)in);
            result=relay_message(&s,message,&reply);free(message);
            if(result<0) {free(reply);puts("Invalid relay frame; stopping.");break;}
            /* A new input acknowledges the previous reply. Slot-aware hosts
             * poll the other filename, so no reader holds this old file open.
             * Legacy hosts still remove .out themselves before sending. */
            DeleteFile((STRPTR)out);
            if(s.reply_slot>=0)sprintf(out,RELAY "%s.r%d",s.id,s.reply_slot);
            else sprintf(out,RELAY "%s.out",s.id);
            if(!publish(out,reply)) {free(reply);break;}
            free(reply);idle=0;done=result;
            if(done && !host_git){
                char metric[64];
                chat_file(metric,sizeof(metric),"",worker_chat,".last-usage");
                save_text(metric,*s.metric?s.metric:"Usage unavailable",127);
            }
        } else if(++idle>(s.seq?(s.images_required?3000:1200):600)) {
            puts("Mac relay timed out. Check the Mac relay and MCP bridge, then send again.");break;
        }
        if(!done)Delay(5);
    }
    if(!done) {s.result=20;publish(stopped,"stopped");}
    if(!s.append(s.result==0?"\n[Mac relay completed]\n":"\n[Mac relay stopped or failed]\n"))s.result=20;
    DeleteFile((STRPTR)in);
end:
    if(owned) {if(published)DeleteFile((STRPTR)request_path);RemPort(&port);}
    cJSON_Delete(request);cJSON_Delete(guides);cJSON_Delete(images);cJSON_Delete(image_files);free(previous);free(task);free(json);free(registry);
    return s.result;
}
int run_relay(void) {return run_relay_mode(0,NULL,NULL);}
int run_git_relay(void) {return run_relay_mode(1,NULL,NULL);}
#include "agent_lifecycle.h"
struct HandoffTurn {const char *profile_id,*task;};
static int handoff_turn(void *context)
{struct HandoffTurn *turn=context;return run_relay_mode(0,turn->profile_id,turn->task);}
int run_relay_handoff(const char *profile_id,const char *task)
{
    struct AgentProfiles *profiles;struct HandoffTurn turn;int selected,result=20;
    if(!profile_id || !task)return 20;profiles=calloc(1,sizeof(*profiles));if(!profiles)return 20;
    if(profiles_load(profiles) && (selected=profile_find(profiles,profile_id))>=0 && profile_is_relay(profiles->items[selected].kind)) {
        turn.profile_id=profile_id;turn.task=task;
        result=agent_lifecycle_context(&profiles->items[selected],handoff_turn,&turn);
    }
    free(profiles);return result;
}

#endif
