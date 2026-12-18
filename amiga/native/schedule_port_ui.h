/* The MUI task is the only writer. A public port wakes it on demand, even
 * when the last schedule is paused. No disk poll or perpetual timer. */
static struct MsgPort *schedule_port;
static void schedule_listen(void)
{
    struct MsgPort *port = CreateMsgPort();
    if (!port) return;
    port->mp_Node.ln_Name = (STRPTR)SCHEDULE_PORT;
    Forbid();
    if (!FindPort((STRPTR)SCHEDULE_PORT)) {
        AddPort(port);
        schedule_port = port;
    }
    Permit();
    if (!schedule_port) DeleteMsgPort(port);
}

static const char *schedule_receive(struct ScheduleEdit *edit)
{
    const char *error;
    struct Schedule *s = &edit->item;
    int profile;
    if (!schedule_valid_store) return "Schedule storage is unavailable.";
    if (!managed_path(s->workspace)) return "Different Workspace root. Restart the client.";
    if (edit->command == PLAN_CREATE) {
        if (!managed_path(s->source) || !exists(s->source) || !exists(s->workspace) ||
            navigation_deleted(s->workspace,1) || navigation_archived(s->workspace,1) ||
            navigation_deleted(s->source,0) || navigation_archived(s->source,0))
            return "Choose a saved, active Workspace or task.";
        if (s->action != SCHED_BUILD) {
            profile = profile_find(&profile_live,s->profile);
            if (profile < 0 || (profile_live.items[profile].kind != 0 &&
                profile_live.items[profile].kind != PROFILE_TINY &&
                !profile_is_relay(profile_live.items[profile].kind)))
                return "Choose a saved agent profile.";
        }
    }
    if (edit->command == PLAN_DELETE && value(schedule_window,MUIA_Window_Open))
        return "Close Scheduled work before deleting a schedule from the CLI.";
    error = schedule_apply(&schedules, edit, schedule_now(), SCHEDULE_FILE);
    if (error) return error;
    if (edit->command == PLAN_DELETE) schedule_selected = -1;
    schedule_refresh();
    if (edit->command == PLAN_ENABLE) arm_timer();
    return NULL;
}

static ULONG schedule_signal(void)
{
    return schedule_port ? 1UL << schedule_port->mp_SigBit : 0;
}

static int schedule_handle_mail(int closing)
{
    struct ScheduleMail *mail;
    const char *error;
    if (!schedule_port) return 0;
    mail = (struct ScheduleMail *)GetMsg(schedule_port);
    if (!mail) return 0;
    if (mail->msg.mn_Length != sizeof(*mail)) {
        if (mail->msg.mn_ReplyPort) ReplyMsg(&mail->msg);
        return 1;
    }
    if (mail->msg.mn_ReplyPort) {
        error = closing ? "Termic is closing." : schedule_receive(&mail->edit);
        if (error) snprintf(mail->edit.error,sizeof(mail->edit.error),"%s",error);
    }
    /* A timed-out caller transfers ownership instead of leaving a dangling
     * reply port. No blocking work between checking and posting the reply. */
    Forbid();
    if (mail->msg.mn_ReplyPort) ReplyMsg(&mail->msg);
    else FreeMem(mail,sizeof(*mail));
    Permit();
    return 1;
}

static void schedule_disconnect(void)
{
    if (!schedule_port) return;
    RemPort(schedule_port);
    while (schedule_handle_mail(1)) {}
    DeleteMsgPort(schedule_port);
    schedule_port = NULL;
}
