/* Recovery reports only the selected workspace. A missing port is not proof
 * that an asynchronous launch has stopped, so this view never removes locks. */
enum { RC_OPEN=6600,RC_CLOSE,RC_REFRESH,RC_STOP,RC_LOG,RC_MESSAGES,RC_QUEUE };
static Object *recovery_window;
static char recovery_root[PATH_SIZE];
static void recovery_refresh(int log)
{
    char body[4096],path[PATH_SIZE],*result,*state,*output=NULL;
    int live=worker_registered(recovery_root),locked,launch,queued,mcp;
    join(path,recovery_root,".busy");locked=exists(path);
    join(path,recovery_root,".launch");launch=exists(path);
    join(path,recovery_root,".queued");queued=exists(path);
    join(path,recovery_root,".mcp-lock");mcp=exists(path);
    join(path,recovery_root,".result");result=read_value(path,31);
    join(path,recovery_root,"state.txt");state=read_value(path,63);
    snprintf(body,sizeof(body),
        "Workspace: %s\n\nWorker: %s\nState: %s\nLast result: %s\n"
        "Busy lock: %s   Launch pending: %s\nTask queue lock: %s   MCP lock: %s\n\n"
        "%s\n\nFollow-up delivery: %s\n"
        "Open Messages to inspect entries before resuming. A failed or uncertain message is never retried automatically.\n\n"
        "Bridge reservations: open Recovery in the Mac / Windows AI Proxy. Stop the proxy first. "
        "A paused gateway needs Workbench inspection before it can be enabled.\n",
        recovery_root,live?"Running (registered)":"No registered worker",state?state:"Unknown",result?result:"None",
        locked?"Present":"None",launch?"Present":"None",queued?"Present":"None",mcp?"Present":"None",
        live?"Stop worker requests cancellation and waits for it to finish.":
        locked||launch||mcp?"Uncertain task state. Inspect Task log and Process Monitor before restarting. Locks have been preserved.":
        queued?"This task is waiting in the task queue. Manage it through Task queue.":"No worker or task lock detected.",
        !message_valid_queue?"Unreadable queue":message_queue.paused?"Paused":"Enabled");
    free(result);free(state);
    if(log){join(path,recovery_root,"job.log");output=read_text(path,RESPONSE_LIMIT);}
    set(recovery_text,MUIA_TextEditor_Contents,log?(output?output:"No readable task log. The worker may still have it open."):body);
    free(output);
}
static int recovery_build_window(void)
{
    recovery_window=ResponsiveWindowObject,MUIA_Window_Title,"Termic: Recovery",
        MUIA_Window_ID,MAKE_ID('T','R','C','V'),MUIA_Window_Width,720,MUIA_Window_Height,420,
        WindowContents,VGroup,Child,editor(&recovery_text,1),
        Child,HGroup,Child,button("Refresh",RC_REFRESH),Child,button("Stop worker",RC_STOP),
        Child,button("Task log",RC_LOG),Child,button("Messages",RC_MESSAGES),
        Child,button("Task queue",RC_QUEUE),Child,button("Close",RC_CLOSE),End,End,End;
    if(!recovery_window)return 0;
    DoMethod(app,OM_ADDMEMBER,recovery_window);notify(recovery_window,MUIA_Window_CloseRequest,TRUE,RC_CLOSE);return 1;
}
static void recovery_event(ULONG id)
{
    switch(id) {
    case RC_OPEN:strcpy(recovery_root,current);recovery_refresh(0);set(recovery_window,MUIA_Window_Open,TRUE);break;
    case RC_CLOSE:set(recovery_window,MUIA_Window_Open,FALSE);break;
    case RC_REFRESH:recovery_refresh(0);break;
    case RC_STOP:cancel_at(recovery_root);recovery_refresh(0);break;
    case RC_LOG:recovery_refresh(1);break;
    case RC_MESSAGES:message_event(MQ_OPEN);break;
    case RC_QUEUE:flow_event(Q_OPEN);break;
    }
}
