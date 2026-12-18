/* Exercise the real CLI, JSON-RPC and storage with a serial test owner.
 * Native port delivery is covered separately in accept_schedule.py. */
#include "../schedule_control.h"
static const char *test_owner(struct ScheduleEdit *edit)
{
    struct Schedules live;
    unsigned long now;
    FILE *f=fopen("Config/schedules.json","r");
    int present=f!=NULL;
    if(f) fclose(f);
    if(!schedules_load(&live,"Config/schedules.json") && present) return "Bad store";
    if(!schedule_parse_time("2026-12-01 00:00",&now)) return "Bad clock";
    return schedule_apply(&live,edit,now,"Config/schedules.json");
}
#define TERMIC_SCHEDULE_SUBMIT test_owner
#include "../mcp.c"
