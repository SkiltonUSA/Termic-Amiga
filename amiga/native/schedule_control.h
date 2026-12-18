/* Studio313, Dominic Skilton
 * - Apply schedule edits in the owner of the live run claims.
 * - Keep all network and command-line input out of the timer loop.
 * Licence: AGPL-3.0-or-later. */
#ifndef TERMIC_SCHEDULE_CONTROL_H
#define TERMIC_SCHEDULE_CONTROL_H
#include "schedule.h"

enum ScheduleCommand { PLAN_CREATE, PLAN_PAUSE, PLAN_ENABLE, PLAN_DELETE };
struct ScheduleEdit {
    int command;
    struct Schedule item;
    char error[144];
};

static inline void schedule_align_weekday(struct Schedule *s)
{
    unsigned day = s->due / 86400UL % 7;
    if (s->repeat == SCHED_WEEKDAYS && (day == 0 || day == 6))
        s->due = schedule_after(s->due, SCHED_WEEKDAYS, s->due);
}

/* Work on a private copy. A failed save must never arm an in-memory job. */
static inline const char *schedule_apply(struct Schedules *live, struct ScheduleEdit *edit,
                                         unsigned long now, const char *path)
{
    struct Schedule *request = &edit->item, *s;
    struct Schedules *next;
    int index;
    if (edit->command == PLAN_CREATE) {
        if (live->count >= SCHEDULE_MAX || live->next_id > 1000000000UL)
            return "Schedule list full.";
        request->id = live->next_id;
        if (!schedule_valid(request) || request->due <= now || request->enabled ||
            request->state != SCHED_READY || request->claimed || request->runs ||
            *request->last_path || request->message_id || request->result)
            return "Use a new paused schedule with a future Amiga local time.";
        schedule_align_weekday(request);
    } else {
        for (index = 0; index < live->count; index++)
            if (live->items[index].id == request->id &&
                workspace_name_equal(live->items[index].workspace, request->workspace)) break;
        if (index == live->count) return "Schedule not found in this Workspace.";
        s = live->items + index;
        if (s->state == SCHED_RUNNING && edit->command != PLAN_PAUSE)
            return "Run active. Pause prevents future runs.";
        if (edit->command == PLAN_ENABLE &&
            (!s->due || s->due <= s->claimed || s->state == SCHED_ATTENTION))
            return "Inspect this run and save a new time before enabling.";
        if (edit->command == PLAN_DELETE && s->enabled)
            return "Pause this schedule before removing it.";
        if (edit->command < PLAN_PAUSE || edit->command > PLAN_DELETE)
            return "Unknown schedule action.";
    }
    next = malloc(sizeof(*next));
    if (!next) return "Insufficient memory.";
    *next = *live;
    if (edit->command == PLAN_CREATE) {
        next->items[next->count++] = *request;
        next->next_id++;
    } else if (edit->command == PLAN_DELETE) {
        next->count--;
        memmove(next->items + index, next->items + index + 1,
                (next->count - index) * sizeof(*s));
    } else {
        next->items[index].enabled = edit->command == PLAN_ENABLE;
    }
    if (!schedules_save(next, path)) {
        free(next);
        return "Schedule write failed. Inspect Config/schedules.json.";
    }
    *live = *next;
    free(next);
    return NULL;
}

#if defined(__AMIGA__) || defined(__VBCC__)
#include <exec/memory.h>
#include <proto/exec.h>
#include <proto/dos.h>
#ifndef SCHEDULE_PORT
#define SCHEDULE_PORT (APP_NAMED?app_profile.port:"Termic.Schedule.1")
#endif
struct ScheduleMail {
    struct Message msg;
    struct ScheduleEdit edit;
};
#endif
#endif
