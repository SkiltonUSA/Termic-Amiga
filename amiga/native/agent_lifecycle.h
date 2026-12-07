/* Explicit native lifecycle scripts; provider host hooks remain disabled. */
#ifndef TERMIC_AGENT_LIFECYCLE_H
#define TERMIC_AGENT_LIFECYCLE_H
#include "native.h"
#include "profiles.h"
#include "vendor/cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int agent_hook(const char *path,const char *phase,const char *expected)
{
    char *raw,*current;cJSON *reply,*output;int ok;
    if(!*path)return 0;
    if(cancel_requested() || !profile_hook_valid(path))return 20;
    current=read_text(path,SOURCE_LIMIT);
    if(!current || (expected && strcmp(current,expected))) {
        free(current);printf("%s hook missing, unreadable or changed during the agent turn: %s\n",phase,path);return 20;
    }
    free(current);printf("%s hook: %s\n",phase,path);fflush(stdout);
    raw=project_execute(!strcmp(strrchr(path,'.'),".py")?"python":"arexx",path);
    reply=raw?cJSON_Parse(raw):NULL;free(raw);
    output=cJSON_GetObjectItem(reply,"output");
    if(cJSON_IsString(output))printf("%s",output->valuestring);
    output=cJSON_GetObjectItem(reply,"error");
    if(cJSON_IsString(output))printf("Hook error: %s\n",output->valuestring);
    ok=cJSON_IsTrue(cJSON_GetObjectItem(reply,"success")) && !cancel_requested();
    cJSON_Delete(reply);return ok?0:20;
}
static int agent_lifecycle_context(const struct AgentProfile *profile,int (*turn)(void *),void *context)
{
    char *after=NULL;int result,hook_result;
    if(profile->readonly || (profile->kind!=0 && !profile_is_relay(profile->kind))) {
        if(*profile->before_hook || *profile->after_hook)puts("Lifecycle hooks inactive for this read-only/native script profile.");
        return turn(context);
    }
    if(*profile->after_hook) {
        after=read_text(profile->after_hook,SOURCE_LIMIT);
        if(!after || !profile_hook_valid(profile->after_hook)) {
            free(after);puts("After-agent hook is unavailable; agent not started.");return 20;
        }
    }
    result=agent_hook(profile->before_hook,"Before agent",NULL);
    if(!result) {
        result=turn(context);
        if(!cancel_requested()) {
            hook_result=agent_hook(profile->after_hook,"After agent",after);
            if(!result)result=hook_result;
        } else result=20;
    }
    free(after);return result;
}
static int agent_plain_turn(void *context)
{return (*(int (**)(void))context)();}
static int agent_lifecycle(const struct AgentProfile *profile,int (*turn)(void))
{return agent_lifecycle_context(profile,agent_plain_turn,&turn);}
#endif
