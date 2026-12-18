/* Studio313, Dominic Skilton | 17 December 2026 | AGPL-3.0-or-later
 * Create one isolated coding task per group member.
 * Publish the entire batch in one paused queue save, never a partial batch. */
static const struct AgentProfile *rg_profile(void)
{
    int n=value(profile_picker,MUIA_Cycle_Active);
    const struct AgentProfile *p;
    if(n<0 || n>=picker_count)return NULL;
    p=&profile_live.items[picker_row[n]];
    return p->kind==0 || profile_is_relay(p->kind)?p:NULL;
}
static int rg_queue_copies(void)
{
    const struct AgentProfile *agent=rg_profile();
    struct TaskFlow *draft;
    struct RepoGroup *copies;
    char path[PATH_SIZE],target[PATH_SIZE],title[120],*wire,*instruction;
    int parents[RG_MAX],i,j,ok=0;
    if(!agent){rg_notice("Choose a coding agent on the Agent tab.");return 0;}
    if(!flow_valid || task_flow.count+rg_data.count>FLOW_MAX){
        rg_notice("Check the queue and available slots.");return 0;
    }
    if(rg_data.count<2 || rg_index(&rg_data,current)<0){
        rg_notice("Link the current task and at least one other.");return 0;
    }
    for(i=0;i<rg_data.count;i++){
        parents[i]=rg_parent(rg_data.member[i]);
        if(parents[i]<0 || busy(rg_data.member[i]) || strlen(project_paths[parents[i]])+strlen("/Tasks/broadcast-0000")>=PATH_SIZE-184){
            rg_notice("Check for busy, missing or long member paths.");return 0;
        }
    }
    if(!rg_save())return 0;
    if(!rg_data.brief[strspn(rg_data.brief," \t\r\n")]){
        rg_notice("Enter a shared brief for the agents.");return 0;
    }
    draft=malloc(sizeof(*draft));copies=calloc(1,sizeof(*copies));instruction=malloc(8193);
    if(!draft || !copies || !instruction){rg_notice("Not enough memory for task copies.");goto done;}
    *draft=task_flow;draft->paused=1;
    strcpy(copies->brief,rg_data.brief);
    for(i=0;i<rg_data.count;i++){
        const char *base=project_paths[parents[i]];
        if(!rg_instruction(&rg_data,i,project_root,instruction,8193) ||
           !broadcast_copy(rg_data.member[i],base,agent,instruction,target) ||
           !rg_add(copies,target))goto failed;
        copies->port[i]=rg_data.port[i];
        snprintf(title,sizeof(title),"Group %d/%d - %.52s - %.36s",i+1,rg_data.count,FilePart(base),agent->name);
        join(path,target,"name.txt");
        if(!save_text(path,title,120) || !flow_add(draft,target,0))goto failed;
    }
    wire=rg_write(copies);if(!wire)goto failed;
    join(path,copies->member[0],".repo-group.json");
    ok=save_text(path,wire,RG_LIMIT);free(wire);
    if(!ok)goto failed;
    for(j=0;j<copies->count;j++){
        queue_marker(copies->member[j],1);
        join(path,copies->member[j],".queued");
        if(!exists(path))goto failed;
    }
    if(!flow_save(draft,QUEUE_FILE))goto failed;
    task_flow=*draft;goto done;
failed:
    ok=0;
    for(j=0;j<copies->count;j++)queue_marker(copies->member[j],0);
    rg_notice("Nothing queued. Check partial copies before retrying.");
done:
    free(draft);free(copies);free(instruction);refresh_mcp_tasks();return ok;
}
