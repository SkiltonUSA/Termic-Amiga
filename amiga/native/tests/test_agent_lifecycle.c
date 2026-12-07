#include "agent_lifecycle.h"
#include "workspace.h"
#include <assert.h>
static int stopped,calls,turns,turn_code,fail_hook,change_after;
int cancel_requested(void){return stopped;}
char *project_execute(const char *action,const char *path)
{
    const char *result=fail_hook?"{\"success\":false,\"output\":\"hook failed\",\"exit_code\":20}":"{\"success\":true,\"output\":\"hook passed\\n\",\"exit_code\":0}";
    char *copy=malloc(strlen(result)+1);assert(copy);strcpy(copy,result);calls++;
    assert(!strcmp(action,"arexx") || !strcmp(action,"python"));
    assert(!strcmp(path,"before.rexx") || !strcmp(path,"after.py"));return copy;
}
static int turn(void)
{
    turns++;if(change_after)assert(save_text("after.py","modified by model",32768));
    if(turn_code==99)stopped=1;
    return turn_code;
}
int main(void)
{
    struct AgentProfiles *profiles=calloc(1,sizeof(*profiles));struct AgentProfile *p;int i;
    assert(profiles);profiles_defaults(profiles);i=profile_add(profiles,5,-1);assert(i>=0);p=&profiles->items[i];
    strcpy(p->before_hook,"before.rexx");strcpy(p->after_hook,"after.py");
    assert(profile_valid(p));assert(save_text("before.rexx","/* fixture */",32768));assert(save_text("after.py","# fixture",32768));
    assert(agent_lifecycle(p,turn)==0 && calls==2 && turns==1);
    fail_hook=1;calls=turns=0;assert(agent_lifecycle(p,turn)==20 && calls==1 && !turns);
    fail_hook=0;turn_code=7;calls=turns=0;assert(agent_lifecycle(p,turn)==7 && calls==2 && turns==1);
    turn_code=99;calls=turns=0;assert(agent_lifecycle(p,turn)==20 && calls==1 && turns==1);
    stopped=turn_code=0;change_after=1;calls=turns=0;assert(agent_lifecycle(p,turn)==20 && calls==1 && turns==1);
    change_after=0;p->readonly=1;calls=turns=0;assert(agent_lifecycle(p,turn)==0 && !calls && turns==1);
    p->readonly=0;remove("after.py");calls=turns=0;assert(agent_lifecycle(p,turn)==20 && !calls && !turns);
    assert(!profile_hook_valid("../outside.py") && !profile_hook_valid("SYS:script.rexx") && !profile_hook_valid("main.c"));
    free(profiles);puts("Agent lifecycle ordering, failures, cancellation, read-only and changed-script protection PASS");return 0;
}
