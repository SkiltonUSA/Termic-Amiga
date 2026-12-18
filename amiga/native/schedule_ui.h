/* Studio313, Dominic Skilton - 2026-12-08
 * - Edit schedules and dispatch through the existing worker lifecycle.
 * - Preserve each claimed slot and report; a reboot is not a retry button.
 * Licence: AGPL-3.0-or-later; see LICENSE. */
#include "schedule_control.h"
enum {SC_OPEN=6900,SC_CLOSE,SC_NEW,SC_SELECT,SC_SAVE,SC_ENABLE,SC_PAUSE,SC_REMOVE,SC_REPORT,SC_TASK};
#ifndef SCHEDULE_FILE
#define SCHEDULE_FILE APP_FILE(schedules,"schedules.json")
#endif
static struct Schedules schedules;
static int schedule_valid_store=1,schedule_selected=-1,schedule_loading;
static unsigned long schedule_checked;
static struct Schedule schedule_draft;
static Object *schedule_window,*schedule_list,*schedule_choices,*schedule_fields_view,*schedule_name,*schedule_when,*schedule_repeat,*schedule_action,
 *schedule_profile,*schedule_context,*schedule_note;
static const char *schedule_repeats[]={"Once","Daily","Weekdays","Weekly","Hourly",NULL};
static const char *schedule_actions[]={"New agent task","New build task","Message this task",NULL};
static const char *schedule_states[]={"Ready","Working","Finished","Needs attention"};
static char schedule_profile_ids[PROFILE_MAX][32],schedule_profile_labels[PROFILE_MAX][64];
static const char *schedule_profile_names[PROFILE_MAX+1]={"No agent",NULL};
static int schedule_profile_count;
static unsigned long schedule_now(void)
{
#ifdef TERMIC_SCHEDULE_NOW
 return TERMIC_SCHEDULE_NOW();
#else
 struct DateStamp d;DateStamp(&d);return (unsigned long)d.ds_Days*86400UL+(unsigned long)d.ds_Minute*60UL+d.ds_Tick/TICKS_PER_SECOND;
#endif
}
static int schedules_pending(void)
{int i;if(!schedule_valid_store)return 0;for(i=0;i<schedules.count;i++)if(schedules.items[i].enabled)return 1;return 0;}
static ULONG schedule_delay(void)
{
 unsigned long now=schedule_now(),wait=30,seconds;int i;
 for(i=0;i<schedules.count;i++)if(schedules.items[i].enabled){
  seconds=schedules.items[i].due>now?schedules.items[i].due-now:5;
  if(seconds<wait)wait=seconds;
 }
 return wait*1000000UL;
}
static int schedule_store(void)
{
 if(schedule_valid_store && schedules_save(&schedules,SCHEDULE_FILE))return 1;
 schedule_valid_store=0;message("Schedule storage failed. Automatic dispatch is disabled; inspect Config/schedules.json and its backup.");return 0;
}
static void schedule_refresh(void)
{
 int i;char row[220],when[24];
 if(!schedule_window || !value(schedule_window,MUIA_Window_Open))return;
 schedule_loading=1;set(schedule_list,MUIA_List_Quiet,TRUE);DoMethod(schedule_list,MUIM_List_Clear);
 for(i=0;i<schedules.count;i++){
  struct Schedule *s=schedules.items+i;
  if(s->due)schedule_format_time(s->due,when);else strcpy(when,"no next run");
  snprintf(row,sizeof(row),"%s | %s | %s | %s",s->name,s->enabled?when:"Paused",schedule_repeats[s->repeat],schedule_states[s->state]);
  DoMethod(schedule_list,MUIM_List_InsertSingle,row,MUIV_List_Insert_Bottom);
 }
 SetAttrs(schedule_list,MUIA_NoNotify,TRUE,MUIA_List_Active,schedule_selected>=0?schedule_selected:MUIV_List_Active_Off,MUIA_List_Quiet,FALSE,TAG_DONE);
 schedule_loading=0;
}
static void schedule_fields(void)
{
 int i,selected=0;char when[24];
 set(schedule_name,MUIA_String_Contents,schedule_draft.name);
 schedule_format_time(schedule_draft.due?schedule_draft.due:schedule_draft.claimed,when);set(schedule_when,MUIA_String_Contents,when);
 set(schedule_repeat,MUIA_Cycle_Active,schedule_draft.repeat);set(schedule_action,MUIA_Cycle_Active,schedule_draft.action);
 for(i=0;i<schedule_profile_count;i++)if(!strcmp(schedule_draft.profile,schedule_profile_ids[i]))selected=i;
 set(schedule_profile,MUIA_Cycle_Active,selected);set(schedule_body,MUIA_TextEditor_Contents,schedule_draft.instruction);
 set(schedule_context,MUIA_Text_Contents,schedule_draft.source);
 set(schedule_context,MUIA_ShortHelp,schedule_draft.source);
}
static void schedule_report_path(const struct Schedule *s,char *path)
{snprintf(path,PATH_SIZE,"%s/.schedules/s%08lx-%08lx.txt",s->workspace,s->id,s->claimed);}
static int schedule_write_report(const struct Schedule *s,const char *status)
{
 char path[PATH_SIZE],text[900],when[24],outcome[80];
 join(path,s->workspace,".schedules");if(!mkdir_safe(path))return 0;
 schedule_report_path(s,path);schedule_format_time(s->claimed,when);
 if(s->state==SCHED_RUNNING)strcpy(outcome,"Pending");
 else snprintf(outcome,sizeof(outcome),"%d (20 may mean unconfirmed)",s->result);
 snprintf(text,sizeof(text),"Schedule: %s\nSlot (Amiga local time): %s\nStatus: %s\nOutcome: %s\nTask: %s\n\nOpen the task for its transcript, source and job.log.\nMessages keep the existing task conversation.\n",s->name,when,status,outcome,s->last_path);
 return save_text(path,text,sizeof(text)-1);
}
static void schedule_completed(const char *path,int result)
{
 int i;
 if(!schedule_valid_store)return;
 for(i=0;i<schedules.count;i++){
  struct Schedule *s=schedules.items+i;int receipt;
  if(s->state!=SCHED_RUNNING || strcmp(s->last_path,path))continue;
  if(s->action==SCHED_MESSAGE && (!message_result_read(path,s->message_id,&receipt) || receipt!=result))result=20;
  schedule_finish(s,result);
  if(!schedule_write_report(s,result?"Needs attention":"Finished"))schedule_finish(s,20);
  schedule_store();schedule_refresh();
 }
}
static int schedule_copy(struct Schedule *s)
{
 char path[PATH_SIZE],title[120];BPTR lock;
 join(path,s->workspace,"Tasks");if(!mkdir_safe(path))return 0;
 lock=CreateDir((STRPTR)s->last_path);if(!lock)return 0;UnLock(lock);
 if(!clone_sources(s->source,s->last_path,0))return 0;
 snprintf(title,sizeof(title),"%s #%lu",s->name,s->runs);join(path,s->last_path,"name.txt");if(!save_text(path,title,119))return 0;
 join(path,s->last_path,"task.txt");if(!save_text(path,s->instruction,4096))return 0;
 join(path,s->last_path,"last-prompt.txt");if(!save_text(path,s->instruction,4096))return 0;
 join(path,s->last_path,"agent-profile");if(!save_text(path,s->profile,31))return 0;
 join(path,s->last_path,"agent-yolo");if(!save_text(path,"0",1))return 0;
 join(path,s->last_path,"state.txt");return save_text(path,"Ready",32);
}
static void schedule_tick(void)
{
 unsigned long now=schedule_now();int i,j,running=0,profile=-1;char target[PATH_SIZE],path[PATH_SIZE];
 struct AgentProfiles *registry;struct Schedule *s;struct MessageQueue *one=NULL;
 if(!schedule_valid_store || (now>=schedule_checked && now-schedule_checked<5))return;schedule_checked=now;
 for(j=0;j<16;j++)if(jobs[j].active)running++;
 if(running>=(task_flow.parallel>=1?task_flow.parallel:1))return;
 for(i=0;i<schedules.count;i++){
 if(!schedule_due(schedules.items+i,now))continue;s=schedules.items+i;
 if(!managed_path(s->source) || !managed_path(s->workspace) || !exists(s->source) || !exists(s->workspace) ||
    navigation_deleted(s->workspace,1) || navigation_archived(s->workspace,1) ||
    navigation_deleted(s->source,0) || navigation_archived(s->source,0))goto invalid;
 /* Copy only saved sources. Never interrupt a user's unsaved buffer. */
 if(busy(s->source) || (workspace_name_equal(current,s->source) &&
    (value(source,MUIA_TextEditor_HasChanged) || value(prompt,MUIA_TextEditor_HasChanged))))continue;
 registry=calloc(1,sizeof(*registry));if(!registry)return;
 if(s->action!=SCHED_BUILD){
  if(!profiles_load(registry) || (profile=profile_find(registry,s->profile))<0 ||
     (registry->items[profile].kind!=0 && registry->items[profile].kind!=PROFILE_TINY && !profile_is_relay(registry->items[profile].kind))){free(registry);goto invalid;}
  if(profile_is_relay(registry->items[profile].kind) && host_job_active()){free(registry);continue;}
 }
 if(s->action==SCHED_MESSAGE){
  if(!message_valid_queue){free(registry);goto invalid;}
  one=calloc(1,sizeof(*one));if(!one){free(registry);return;}one->next_id=message_queue.next_id;
  if(!messages_add(one,s->source,registry->items+profile,s->instruction)){free(one);free(registry);goto invalid;}
  message_queue.next_id=one->next_id;
  if(!message_store()){free(one);free(registry);return;}
  strcpy(target,s->source);
 }else snprintf(target,sizeof(target),"%s/Tasks/s%08lx-%08lx",s->workspace,s->id,s->due);
 free(registry);break;
 }
 if(i==schedules.count)return;
 if(!managed_path(target)){free(one);goto invalid;}
 /* Claim and persist the slot BEFORE creating files or launching anything. */
 if(!schedule_claim(s,now,target)){free(one);return;}
 if(one)s->message_id=one->items[0].id;
 if(!schedule_store()){free(one);return;}
 if(one){
  one->items[0].state=MESSAGE_SENDING;join(path,target,".message-result");
  if((!DeleteFile(path) && IoErr()!=ERROR_OBJECT_NOT_FOUND) || !message_job_write(target,one->items)){free(one);goto failed;}
  free(one);
 }else if(!schedule_copy(s))goto failed;
 if(!schedule_write_report(s,"Launch claimed; completion pending"))goto failed;
 if(!launch_at(target,s->action==SCHED_BUILD?"--build":s->action==SCHED_MESSAGE?"--message":"--agent",-1))goto failed;
 refresh_mcp_tasks();schedule_refresh();return;
failed:
 schedule_finish(s,20);schedule_write_report(s,"Launch failed or uncertain; inspect before enabling again");schedule_store();schedule_refresh();return;
invalid:
 schedule_finish(s,20);schedule_store();schedule_refresh();message("Schedule paused: its source, Workspace or agent is no longer available.");
}
static void schedule_startup(void)
{
 int i,changed=0;
 schedule_valid_store=schedules_load(&schedules,SCHEDULE_FILE) || !exists(SCHEDULE_FILE);
 if(!schedule_valid_store){message("Schedules unreadable; restore Config/schedules.json.bak. Nothing will run.");return;}
 for(i=0;i<schedules.count;i++)if(schedules.items[i].state==SCHED_RUNNING){
  struct Schedule *s=schedules.items+i;
  /* The GUI may have missed completion. Preserve the claim, do not infer a
   * fresh run from a stale result belonging to a different invocation. */
  schedule_finish(s,20);schedule_write_report(s,"Interrupted monitoring; inspect task and workers before enabling again");changed=1;
 }
 if(changed)schedule_store();if(schedules_pending())arm_timer();
}
static int schedule_build_window(void)
{
 schedule_window=ResponsiveWindowObject,MUIA_Window_Title,"Termic: Scheduled work",
  MUIA_Window_ID,MAKE_ID('T','S','C','H'),MUIA_Window_Width,720,MUIA_Window_Height,580,
  WindowContents,VGroup,Child,elastic_label("Schedules run while Termic is open. Times use the Amiga clock."),
  Child,schedule_choices=list(&schedule_list),
  Child,schedule_fields_view=mui_viewport(VGroup,
   Child,ColGroup(2),Child,label("Name"),Child,schedule_name=entry(80),
   Child,label("Next run"),Child,schedule_when=entry(20),
   Child,label("Repeat"),Child,schedule_repeat=cycle(schedule_repeats),
   Child,label("Action"),Child,schedule_action=cycle(schedule_actions),
   Child,label("Agent"),Child,schedule_profile=cycle(schedule_profile_names),End,
   Child,schedule_context=elastic_label("Select a Workspace, then New"),End),
   Child,label("Instruction / message"),Child,editor(&schedule_body,0),
  Child,schedule_note=elastic_label("Save creates a paused schedule. Enable explicitly starts automatic dispatch."),
  Child,ColGroup(3),MUIA_Group_SameSize,TRUE,Child,form_button("New",SC_NEW),Child,form_button("Save",SC_SAVE),Child,form_button("Enable",SC_ENABLE),
   Child,form_button("Pause",SC_PAUSE),Child,form_button("Last task",SC_TASK),Child,form_button("Report",SC_REPORT),
   Child,form_button("Remove",SC_REMOVE),Child,HVSpace,Child,form_button("Close",SC_CLOSE),End,End,End;
 if(!schedule_window)return 0;DoMethod(app,OM_ADDMEMBER,schedule_window);
 /* Scroll the fields on small screens, without hiding the instruction editor
  * inside that viewport. The list does not need the lion's share of the space. */
 set(schedule_choices,MUIA_VertWeight,20);
 set(schedule_fields_view,MUIA_VertWeight,120);
 notify(schedule_window,MUIA_Window_CloseRequest,TRUE,SC_CLOSE);
 notify(schedule_list,MUIA_List_Active,MUIV_EveryTime,SC_SELECT);
 set(schedule_when,MUIA_ShortHelp,"YYYY-MM-DD HH:MM, using Amiga local time. One overdue slot runs on return; missed repeats are skipped.");
 set(schedule_profile,MUIA_ShortHelp,"Uses this profile's saved settings at dispatch. New task copies have YOLO off; messages retain the task's existing conversation settings.");
 return 1;
}
static void schedule_event(ULONG id)
{
 int n=value(schedule_list,MUIA_List_Active),i;char *text,path[PATH_SIZE];struct Schedules *next;struct Schedule *s;
 unsigned long now=schedule_now();
 switch(id){
 case SC_OPEN:
  schedule_profile_count=0;
  for(i=0;i<profile_live.count;i++)if(profile_live.items[i].kind==0 || profile_live.items[i].kind==PROFILE_TINY || profile_is_relay(profile_live.items[i].kind)){
   int k=schedule_profile_count++;strcpy(schedule_profile_ids[k],profile_live.items[i].id);strcpy(schedule_profile_labels[k],profile_live.items[i].name);schedule_profile_names[k]=schedule_profile_labels[k];
  }
  schedule_profile_names[schedule_profile_count]=NULL;set(schedule_profile,MUIA_Cycle_Entries,schedule_profile_names);
  set(schedule_window,MUIA_Window_Open,TRUE);schedule_refresh();schedule_event(SC_NEW);break;
 case SC_CLOSE:set(schedule_window,MUIA_Window_Open,FALSE);break;
 case SC_NEW:
  schedule_selected=-1;memset(&schedule_draft,0,sizeof(schedule_draft));schedule_draft.due=(now/60+1)*60;
  snprintf(schedule_draft.source,sizeof(schedule_draft.source),"%s",current);snprintf(schedule_draft.workspace,sizeof(schedule_draft.workspace),"%s",project);
  if(schedule_profile_count)strcpy(schedule_draft.profile,schedule_profile_ids[0]);
  set(schedule_list,MUIA_List_Active,MUIV_List_Active_Off);schedule_fields();break;
 case SC_SELECT:
  if(schedule_loading || n<0 || n>=schedules.count)break;
  schedule_selected=n;schedule_draft=schedules.items[n];schedule_fields();break;
 case SC_SAVE:
  if(!schedule_valid_store || (schedule_selected>=0 && schedules.items[schedule_selected].state==SCHED_RUNNING)){
   set(schedule_note,MUIA_Text_Contents,"Wait for this run to finish before editing its schedule.");break;
  }
  next=malloc(sizeof(*next));if(!next)break;*next=schedules;
  n=schedule_selected;
  if(n<0){if(next->count==SCHEDULE_MAX || next->next_id>1000000000UL){free(next);set(schedule_note,MUIA_Text_Contents,"Schedule list full. Remove an unused schedule first.");break;}n=next->count++;schedule_draft.id=next->next_id++;}
  s=next->items+n;if(schedule_selected<0)*s=schedule_draft;
  snprintf(s->name,sizeof(s->name),"%s",(char *)value(schedule_name,MUIA_String_Contents));
  s->action=value(schedule_action,MUIA_Cycle_Active);s->repeat=value(schedule_repeat,MUIA_Cycle_Active);
  i=value(schedule_profile,MUIA_Cycle_Active);if(i>=0 && i<schedule_profile_count)strcpy(s->profile,schedule_profile_ids[i]);
  text=(char *)DoMethod(schedule_body,MUIM_TextEditor_ExportText);
  if(!text || strlen(text)>4096 || !schedule_parse_time((char *)value(schedule_when,MUIA_String_Contents),&s->due) ||
     s->due<=now || s->due<=s->claimed || !managed_path(s->source) || !managed_path(s->workspace)){
   if(text)FreeVec(text);free(next);set(schedule_note,MUIA_Text_Contents,"Use a future YYYY-MM-DD HH:MM time and a saved Workspace; instruction limit is 4096 bytes.");break;
  }
  strcpy(s->instruction,text);FreeVec(text);s->enabled=0;s->state=SCHED_READY;
  schedule_align_weekday(s);
  if(schedule_valid(s) && schedules_save(next,SCHEDULE_FILE)){
   schedules=*next;schedule_selected=n;schedule_draft=schedules.items[n];schedule_refresh();schedule_fields();
   set(schedule_note,MUIA_Text_Contents,"Saved paused. Enable to allow runs with the selected profile's saved settings.");
  }else set(schedule_note,MUIA_Text_Contents,"Cannot save. Check name, instruction, profile and storage.");
  free(next);break;
 case SC_ENABLE:case SC_PAUSE:case SC_REMOVE:
  if(!schedule_valid_store || n<0 || n>=schedules.count)break;s=schedules.items+n;
  if(s->state==SCHED_RUNNING && id!=SC_PAUSE){set(schedule_note,MUIA_Text_Contents,"This run is active. Pause prevents future runs; use the task's Stop control for this run.");break;}
  if(id==SC_ENABLE && (!s->due || s->due<=s->claimed || s->state==SCHED_ATTENTION)){
   set(schedule_note,MUIA_Text_Contents,"Inspect the previous run, choose a future time and Save before enabling.");break;
  }
  next=malloc(sizeof(*next));if(!next)break;*next=schedules;
  if(id==SC_REMOVE){memmove(next->items+n,next->items+n+1,(next->count-n-1)*sizeof(*s));next->count--;}
  else next->items[n].enabled=id==SC_ENABLE;
  if(schedules_save(next,SCHEDULE_FILE)){schedules=*next;schedule_selected=id==SC_REMOVE?-1:n;schedule_refresh();if(schedules_pending())arm_timer();}
  else set(schedule_note,MUIA_Text_Contents,"Schedule change could not be saved.");free(next);break;
 case SC_TASK:case SC_REPORT:
  if(n<0 || n>=schedules.count || !*schedules.items[n].last_path)break;s=schedules.items+n;
  if(id==SC_TASK)flow_open_task(s->last_path);
  else {schedule_report_path(s,path);text=read_text(path,1024);if(text){job_output(text);free(text);workspace_select(2);}}
  break;
 }
}
