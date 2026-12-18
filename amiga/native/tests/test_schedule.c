/* Studio313, Dominic Skilton - 2026-12-08
 * - Exercise native feature behavior with isolated synthetic fixtures.
 * - Keep failures reproducible and production workspaces untouched.
 * Licence: AGPL-3.0-or-later; see LICENSE. */
#include "../schedule_control.h"
#include <assert.h>
static unsigned long instant(const char *text)
{unsigned long value;assert(schedule_parse_time(text,&value));return value;}
static void seed(struct Schedule *s)
{
 memset(s,0,sizeof(*s));s->id=1;s->due=instant("2026-12-08 09:00");s->enabled=1;
 strcpy(s->name,"Morning review");strcpy(s->source,"Work:Demo");strcpy(s->workspace,"Work:Demo");
 strcpy(s->profile,"codex");strcpy(s->instruction,"Review changes and report tests.");
}
static void test_owned_changes(void)
{
 struct Schedules *all=calloc(1,sizeof(*all));
 struct ScheduleEdit op={0};
 unsigned long now=instant("2026-12-10 00:00");
 assert(all);all->next_id=1;
 seed(&op.item);op.item.enabled=0;
 assert(schedule_apply(all,&op,now,"edit.json")); /* stale date */
 op.item.due=instant("2026-12-12 09:00");op.item.repeat=SCHED_WEEKDAYS;
 assert(schedule_apply(all,&op,now,"missing/edit.json"));
 assert(!all->count && all->next_id==1);
 assert(!schedule_apply(all,&op,now,"edit.json"));
 assert(all->items[0].due==instant("2026-12-14 09:00") && !all->items[0].enabled);
 op.command=PLAN_ENABLE;strcpy(op.item.workspace,"Work:Other");
 assert(schedule_apply(all,&op,now,"edit.json"));
 strcpy(op.item.workspace,"Work:Demo");
 assert(schedule_apply(all,&op,now,"missing/edit.json") && !all->items[0].enabled);
 assert(!schedule_apply(all,&op,now,"edit.json") && all->items[0].enabled);
 op.command=PLAN_DELETE;assert(schedule_apply(all,&op,now,"edit.json"));
 assert(schedule_claim(all->items,all->items[0].due,"Work:Demo/Tasks/due"));
 op.command=PLAN_PAUSE;assert(!schedule_apply(all,&op,now,"edit.json"));
 assert(!all->items[0].enabled && all->items[0].state==SCHED_RUNNING);
 op.command=PLAN_DELETE;assert(schedule_apply(all,&op,now,"edit.json"));
 schedule_finish(all->items,20);op.command=PLAN_ENABLE;assert(schedule_apply(all,&op,now,"edit.json"));
 op.command=PLAN_DELETE;assert(!schedule_apply(all,&op,now,"edit.json"));
 assert(!all->count && all->next_id==2);free(all);
}
int main(void)
{
 struct Schedules *all=calloc(1,sizeof(*all)),*loaded=calloc(1,sizeof(*loaded));struct Schedule *s;
 char text[24],*json;unsigned long n; cJSON *doc,*rows,*row;
 test_owned_changes();assert(all && loaded);all->next_id=2;all->count=1;s=all->items;seed(s);
 assert(instant("1978-01-01 00:00")==0);
 {
  const unsigned long values[]={0,0x7fffffffUL,0x80000000UL,3534570900UL,SCHEDULE_LAST};
  int i;
  for(i=0;i<5;i++){
   row=cJSON_CreateNumber(values[i]);assert(schedule_unsigned(row,&n) && n==values[i]);cJSON_Delete(row);
  }
  row=cJSON_CreateNumber(2147483648.5);assert(!schedule_unsigned(row,&n));cJSON_Delete(row);
  row=cJSON_CreateNumber(4294967296.0);assert(!schedule_unsigned(row,&n));cJSON_Delete(row);
  s->due=instant("2090-01-02 09:15");
  assert(schedules_save(all,"later.json") && schedules_load(loaded,"later.json"));
  assert(loaded->items[0].due==3534570900UL);
  seed(s);
 }
 assert(!schedule_parse_time("2026-2-09 12:00",&n));assert(!schedule_parse_time("2026-12-08 12:0x",&n));
 assert(!schedule_parse_time("2026-02-29 12:00",&n));assert(!schedule_parse_time("2100-01-01 00:00",&n));
 assert(!schedule_parse_time("2026-12-08 24:00",&n));assert(!schedule_parse_time("2026-12-08 12:30 rubbish",&n));
 n=instant("2000-02-29 23:59");schedule_format_time(n,text);assert(!strcmp(text,"2000-02-29 23:59"));
 assert(schedule_after(instant("2026-12-11 09:00"),SCHED_WEEKDAYS,instant("2026-12-11 09:00"))==instant("2026-12-14 09:00"));
 assert(schedule_after(s->due,SCHED_WEEKLY,instant("2027-01-01 12:00"))==instant("2027-01-05 09:00"));
 assert(schedule_after(s->due,SCHED_HOURLY,s->due+9000)==s->due+10800);
 assert(!schedule_after(SCHEDULE_LAST-10,SCHED_DAILY,SCHEDULE_LAST));
 assert(!schedule_due(s,s->due-1));assert(schedule_due(s,s->due));
 n=s->due;s->repeat=SCHED_DAILY;
 assert(schedule_claim(s,n+3*86400UL,"Work:Demo/Tasks/s0001"));assert(s->due==n+4*86400UL);
 assert(!schedule_claim(s,n+5*86400UL,"Work:Demo/Tasks/s0002")); /* running never repeats */
 assert(schedule_valid(s));assert(schedules_save(all,"schedules.json"));assert(schedules_load(loaded,"schedules.json"));
 assert(loaded->items[0].claimed==n && loaded->items[0].state==SCHED_RUNNING);
 schedule_finish(s,0);assert(!schedule_due(s,n));assert(schedule_due(s,s->due));
 assert(schedule_claim(s,s->due,"Work:Demo/Tasks/s0002"));schedule_finish(s,20);
 assert(!s->enabled && !schedule_due(s,s->due+86400UL));
 seed(s);assert(schedule_claim(s,s->due,"Work:Demo/Tasks/once"));assert(!s->due && !s->enabled);
 schedule_finish(s,0);assert(!schedule_due(s,SCHEDULE_LAST));
 seed(s);assert(!schedule_claim(s,s->due,"Work:Demo/../outside"));
 assert(!schedule_claim(s,s->due,"Work:Demo;Execute"));
 /* A backward clock cannot replay a slot whose claim has been saved. */
 s->repeat=SCHED_DAILY;n=s->due;assert(schedule_claim(s,n,"Work:Demo/Tasks/clock"));schedule_finish(s,0);
 assert(!schedule_due(s,n-86400));
 assert(schedules_save(all,"schedules.json"));json=read_text("schedules.json",SCHEDULE_LIMIT);assert(json);
 doc=cJSON_Parse(json);free(json);assert(doc);rows=cJSON_GetObjectItem(doc,"items");
 row=cJSON_Duplicate(cJSON_GetArrayItem(rows,0),1);assert(row);cJSON_AddItemToArray(rows,row);
 json=cJSON_PrintUnformatted(doc);assert(save_text("schedules.json",json,SCHEDULE_LIMIT));free(json);cJSON_Delete(doc);
 assert(!schedules_load(loaded,"schedules.json") && loaded->count==0);
 seed(s);s->enabled=2;assert(!schedules_save(all,"bad.json"));
 /* The advertised 16 x 4096-byte limit includes JSON escaping overhead. */
 all->count=SCHEDULE_MAX;all->next_id=SCHEDULE_MAX+1;
 {int i;for(i=0;i<SCHEDULE_MAX;i++){
   seed(all->items+i);all->items[i].id=i+1;
   memset(all->items[i].instruction,'"',4096);all->items[i].instruction[4096]=0;
  }}
 assert(schedules_save(all,"full.json"));assert(schedules_load(loaded,"full.json"));
 assert(loaded->count==SCHEDULE_MAX && strlen(loaded->items[15].instruction)==4096);
 free(all);free(loaded);puts("Schedules: calendar, repeats, skipped slots, claims, clock reversal, restart and invalid stores PASS");return 0;
}
