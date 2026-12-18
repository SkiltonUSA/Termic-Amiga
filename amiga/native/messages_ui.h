#include "messages.h"
enum { MQ_OPEN=6500,MQ_CLOSE,MQ_ADD,MQ_REMOVE,MQ_RESUME,MQ_PAUSE,MQ_SELECT,MQ_TASK,MQ_CLEAR };
#ifndef MESSAGES_FILE
#define MESSAGES_FILE APP_FILE(messages,"messages.json")
#endif
static struct MessageQueue message_queue;
static Object *message_window,*message_list,*message_note,*message_target;
static int message_valid_queue;
static char message_compose_root[PATH_SIZE];
static const char *message_states[]={"Waiting","Sending","Needs attention","Sent"};
static void message_refresh(void)
{
    int i,active;char row[256],target[450];
    if(!message_window || !value(message_window,MUIA_Window_Open))return;
    active=value(message_list,MUIA_List_Active);set(message_list,MUIA_List_Quiet,TRUE);DoMethod(message_list,MUIM_List_Clear);
    for(i=0;i<message_queue.count;i++) {
        struct Followup *m=message_queue.items+i;char preview[80];unsigned n;
        for(n=0;n<sizeof(preview)-1 && m->text[n];n++)preview[n]=(unsigned char)m->text[n]<32?' ':m->text[n];preview[n]=0;
        snprintf(row,sizeof(row),"%lu  %-15s  %s  %s",m->id,message_states[m->state],m->profile,preview);
        DoMethod(message_list,MUIM_List_InsertSingle,row,MUIV_List_Insert_Bottom);
    }
    SetAttrs(message_list,MUIA_List_Active,active<message_queue.count?active:MUIV_List_Active_Off,MUIA_List_Quiet,FALSE,TAG_DONE);
    DoMethod(message_list,MUIM_List_Redraw,MUIV_List_Redraw_All);
    snprintf(target,sizeof(target),"New message for: %s",message_compose_root);set(message_target,MUIA_Text_Contents,target);
    set(message_note,MUIA_Text_Contents,!message_valid_queue?"Message queue unreadable. Restore Config/messages.json.bak and restart.":
        message_queue.paused?"Paused. Resume sends waiting messages when their workspaces are idle.":
        "Enabled. One message at a time; failure pauses delivery. Task instructions stay unchanged.");
}
static int message_store(void)
{
    if(messages_save(&message_queue,MESSAGES_FILE))return 1;
    message_queue.paused=1;message_valid_queue=0;
    message("Cannot save follow-up queue. Delivery disabled; inspect storage before restarting.");return 0;
}
static int message_host_job(const char *path)
{
    struct Followup m;
    return !message_job_read(path,&m) || profile_is_relay(m.kind);
}
static void message_completed(const char *path,int result)
{
    int i,receipt,changed=0;
    for(i=0;i<message_queue.count;i++) {
        struct Followup *m=message_queue.items+i;if(strcmp(m->path,path))continue;
        if(m->state==MESSAGE_SENDING) {
            m->state=!result && message_result_read(path,m->id,&receipt) && !receipt?MESSAGE_SENT:MESSAGE_ATTENTION;
            if(m->state==MESSAGE_ATTENTION)message_queue.paused=1;changed=1;
        } else if(result && m->state==MESSAGE_WAITING) {message_queue.paused=1;changed=1;}
    }
    if(changed) {message_store();message_refresh();}
}
static int messages_pending(void) {return message_valid_queue && messages_next(&message_queue)>=0;}
static void message_tick(void)
{
    int n,i,running=0;struct Followup *m;struct AgentProfiles *registry;char path[PATH_SIZE];
    if(!message_valid_queue || (n=messages_next(&message_queue))<0)return;
    m=message_queue.items+n;
    for(i=0;i<16;i++)if(jobs[i].active)running++;
    if(running>=(task_flow.parallel>=1?task_flow.parallel:1) || busy(m->path) ||
       (profile_is_relay(m->kind) && host_job_active())){arm_timer();return;}
    registry=calloc(1,sizeof(*registry));
    if(!registry || !managed_path(m->path) || !exists(m->path) || !profiles_load(registry) ||
       (i=profile_find(registry,m->profile))<0 || !message_profile_matches(m,registry->items+i)) {
        free(registry);m->state=MESSAGE_ATTENTION;message_queue.paused=1;message_store();message_refresh();
        message("Follow-up paused: workspace/profile changed. Inspect the message before queueing again.");return;
    }
    free(registry);
    /* Persist intent before submitting a worker. An uncertain launch is never
     * retried automatically, including after a GUI restart. */
    join(path,m->path,".message-result");
    if(!DeleteFile((STRPTR)path) && IoErr()!=ERROR_OBJECT_NOT_FOUND)goto failed;
    m->state=MESSAGE_SENDING;
    if(!message_job_write(m->path,m))goto failed;
    if(!message_store())return;
    if(!launch_at(m->path,"--message",-1))goto failed;
    message_refresh();return;
failed:m->state=MESSAGE_ATTENTION;message_queue.paused=1;message_store();message_refresh();
    message("Follow-up could not start. Inspect its log and queue entry; it has not been retried.");
}
static void message_startup(void)
{
    int i,changed=0,rc;
    message_valid_queue=messages_load(&message_queue,MESSAGES_FILE) || !exists(MESSAGES_FILE);
    if(!message_valid_queue)return;
    for(i=0;i<message_queue.count;i++) {
        struct Followup *m=message_queue.items+i;
        if(m->state==MESSAGE_SENDING) {
            if(worker_registered(m->path))attach_job(m->path);
            else {
                m->state=message_result_read(m->path,m->id,&rc) && !rc?MESSAGE_SENT:MESSAGE_ATTENTION;changed=1;
            }
        }
    }
    if(changed)message_store();
}
static int message_build_window(void)
{
    message_window=ResponsiveWindowObject,MUIA_Window_Title,"Termic: Follow-up messages",
        MUIA_Window_ID,MAKE_ID('T','M','S','G'),MUIA_Window_Width,760,MUIA_Window_Height,480,
        WindowContents,VGroup,Child,message_note=label("Paused"),Child,list(&message_list),
        Child,message_target=label("New message for current workspace"),
        Child,editor(&message_editor,0),Child,HGroup,Child,button("Queue message",MQ_ADD),
        Child,button("Resume",MQ_RESUME),Child,button("Pause",MQ_PAUSE),End,
        Child,HGroup,Child,button("Open task",MQ_TASK),Child,button("Remove",MQ_REMOVE),
        Child,button("Clear sent",MQ_CLEAR),Child,HVSpace,Child,button("Close",MQ_CLOSE),End,End,End;
    if(!message_window)return 0;
    DoMethod(app,OM_ADDMEMBER,message_window);
    notify(message_window,MUIA_Window_CloseRequest,TRUE,MQ_CLOSE);
    notify(message_list,MUIA_List_Active,MUIV_EveryTime,MQ_SELECT);
    set(message_editor,MUIA_ShortHelp,"Up to 4096 bytes. Queuing keeps the task's selected agent profile. Resume settings apply; Tiny does not gain model conversation context.");return 1;
}
static void message_event(ULONG id)
{
    int i,n=value(message_list,MUIA_List_Active);char path[PATH_SIZE],*text,*selected;
    struct MessageQueue *next;struct AgentProfiles *registry;
    switch(id) {
    case MQ_OPEN:
        if(!*message_compose_root)strcpy(message_compose_root,current);
        set(message_window,MUIA_Window_Open,TRUE);message_refresh();break;
    case MQ_CLOSE:
        text=(char *)DoMethod(message_editor,MUIM_TextEditor_ExportText);
        if(text && !*text)message_compose_root[0]=0;
        if(text)FreeVec(text);set(message_window,MUIA_Window_Open,FALSE);break;
    case MQ_SELECT:
        if(n>=0 && n<message_queue.count)set(message_list,MUIA_ShortHelp,message_queue.items[n].text);break;
    case MQ_TASK:if(n>=0 && n<message_queue.count)flow_open_task(message_queue.items[n].path);break;
    case MQ_ADD:
        if(!message_valid_queue || !*message_compose_root)break;
        registry=calloc(1,sizeof(*registry));next=malloc(sizeof(*next));
        text=(char *)DoMethod(message_editor,MUIM_TextEditor_ExportText);
        join(path,message_compose_root,"agent-profile");selected=read_text(path,31);
        if(selected)selected[strcspn(selected,"\r\n")]=0;
        if(registry && next && text && profiles_load(registry) &&
           (i=profile_find(registry,selected?selected:PROFILE_DEFAULT))>=0) {
            *next=message_queue;
            if(messages_add(next,message_compose_root,registry->items+i,text) && messages_save(next,MESSAGES_FILE)) {
                message_queue=*next;set(message_editor,MUIA_TextEditor_Contents,"");
                strcpy(message_compose_root,current);message_refresh();
                if(!message_queue.paused) {message_tick();arm_timer();}
            } else set(message_note,MUIA_Text_Contents,"Cannot queue: limit 16 messages / 4096 bytes, unsupported profile, or storage failure.");
        } else set(message_note,MUIA_Text_Contents,"Cannot read the selected task profile or composer.");
        free(selected);free(registry);free(next);if(text)FreeVec(text);break;
    case MQ_RESUME:
        if(!message_valid_queue)break;
        for(i=0;i<message_queue.count;i++)if(message_queue.items[i].state==MESSAGE_ATTENTION)break;
        if(i<message_queue.count) {set(message_note,MUIA_Text_Contents,"Inspect and remove attention entries before resuming. Queue a retry explicitly if needed.");break;}
        message_queue.paused=0;if(message_store()){message_refresh();message_tick();}break;
    case MQ_PAUSE:message_queue.paused=1;if(message_valid_queue)message_store();message_refresh();break;
    case MQ_REMOVE:case MQ_CLEAR:
        if(!message_valid_queue)break;
        next=malloc(sizeof(*next));if(!next)break;*next=message_queue;
        if(id==MQ_REMOVE)messages_remove(next,n);
        else for(i=next->count-1;i>=0;i--)if(next->items[i].state==MESSAGE_SENT)messages_remove(next,i);
        if(messages_save(next,MESSAGES_FILE)){message_queue=*next;message_refresh();}
        else set(message_note,MUIA_Text_Contents,"Cannot save changes to the queue.");
        free(next);break;
    }
}
