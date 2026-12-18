/* The native editor owns schedules. Ask it to persist each change exactly
 * once. An unanswered request is never retried behind the user's back. */
#include "schedule_control.h"
#ifndef TERMIC_SCHEDULE_SUBMIT
#define TERMIC_SCHEDULE_SUBMIT schedule_submit
static const char *schedule_submit(struct ScheduleEdit *edit)
{
#if defined(__AMIGA__) || defined(__VBCC__)
    struct ScheduleMail *mail = AllocMem(sizeof(*mail), MEMF_PUBLIC | MEMF_CLEAR);
    struct MsgPort *reply = CreateMsgPort(), *ui;
    int ticks;
    if (!mail || !reply) {
        if (reply) DeleteMsgPort(reply);
        if (mail) FreeMem(mail,sizeof(*mail));
        return "Cannot allocate a schedule request.";
    }
    mail->msg.mn_ReplyPort = reply;
    mail->msg.mn_Length = sizeof(*mail);
    mail->edit = *edit;
    Forbid();
    ui = FindPort((STRPTR)SCHEDULE_PORT);
    if (ui) PutMsg(ui,&mail->msg);
    Permit();
    if (ui) {
        for (ticks = 0; ticks < 500; ticks++) {
            if (GetMsg(reply)) break;
            Delay(1);
        }
        if (ticks == 500) {
            Forbid();
            if (!GetMsg(reply)) {
                mail->msg.mn_ReplyPort = NULL;
                mail = NULL; /* Recipient now owns the allocation. */
            }
            Permit();
        }
    }
    DeleteMsgPort(reply);
    if (!mail) return "Unconfirmed schedule change. Check the list before retrying.";
    *edit = mail->edit;
    FreeMem(mail,sizeof(*mail));
    if (ui) return *edit->error ? edit->error : NULL;
#else
    (void)edit;
#endif
    return "Open the updated Termic application before changing schedules.";
}

#endif
static const char *schedule_request(int op, cJSON *args, struct ScheduleEdit *edit)
{
    static const char *actions[] = {"agent","build","message"};
    static const char *repeats[] = {"once","daily","weekdays","weekly","hourly"};
    struct Schedule *s = &edit->item;
    const char *id = str(args,"id"), *action = str(args,"action");
    const char *repeat = str(args,"repeat"), *when = str(args,"due_local");
    const char *name = str(args,"name"), *profile = str(args,"agent"), *body = str(args,"instruction");
    char base[512], target[512];
    edit->command = op;
    if (!project_path(str(args,"project"),base) || strlen(base) >= sizeof(s->workspace))
        return "Unknown Workspace.";
    strcpy(s->workspace,base);
    if (op != PLAN_CREATE) {
        if (!id || !*id || *id=='0' || strlen(id)>10 || strspn(id,"0123456789") != strlen(id) ||
            (s->id = strtoul(id,NULL,10)) > 1000000000UL)
            return "Use the decimal schedule ID.";
        return TERMIC_SCHEDULE_SUBMIT(edit);
    }
    if (!name || !*name || strlen(name)>=sizeof(s->name) || !when || !schedule_parse_time(when,&s->due))
        return "Use a name up to 79 bytes and due_local YYYY-MM-DD HH:MM.";
    if (!action) return "Missing action.";
    for (s->action=0; s->action<=SCHED_MESSAGE; s->action++)
        if (!strcmp(action,actions[s->action])) break;
    if (repeat) for (s->repeat=0; s->repeat<=SCHED_HOURLY; s->repeat++)
        if (!strcmp(repeat,repeats[s->repeat])) break;
    if (s->action>SCHED_MESSAGE || s->repeat>SCHED_HOURLY)
        return "Use agent, build or message and once, hourly, daily, weekdays or weekly.";
    if (str(args,"task")) {
        if (!task_path(args,target) || strlen(target)>=sizeof(s->source))
            return "Unknown task.";
        strcpy(s->source,target);
    } else strcpy(s->source,base);
    if (s->action != SCHED_BUILD && (!profile || !*profile || !body || !*body))
        return "Agent and message schedules need an agent ID and instruction.";
    if ((profile && strlen(profile)>=sizeof(s->profile)) || (body && strlen(body)>=sizeof(s->instruction)))
        return "Agent ID or instruction too long.";
    strcpy(s->name,name);
    if (profile) strcpy(s->profile,profile);
    if (body) strcpy(s->instruction,body);
    s->id = 1; /* The owner allocates the actual ID when committing. */
    if (!schedule_valid(s)) return "Invalid schedule fields.";
    return TERMIC_SCHEDULE_SUBMIT(edit);
}

static int schedule_change(int op, cJSON *args, char *reply, size_t size)
{
    struct ScheduleEdit *edit = calloc(1,sizeof(*edit));
    const char *error = edit ? schedule_request(op,args,edit) : "Out of memory.";
    if (error) snprintf(reply,size,"%s",error);
    else snprintf(reply,size,"{\"id\":\"%lu\",\"status\":\"%s\"}",edit->item.id,
        op==PLAN_ENABLE ? "enabled" : op==PLAN_DELETE ? "deleted" : "paused");
    free(edit);
    return error == NULL;
}
