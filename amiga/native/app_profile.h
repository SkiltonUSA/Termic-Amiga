/* Studio313, Dominic Skilton — 17 December 2026. AGPL-3.0-or-later.
 * Keep application settings and task state separate from agent selections.
 * Paths are fixed for the lifetime of a process, including background jobs. */
#ifndef TERMIC_APP_PROFILE_H
#define TERMIC_APP_PROFILE_H
#include <string.h>
#include <stdio.h>
#ifndef APP_START_FILE
#define APP_START_FILE "Termic:Config/start-profile"
#endif
#ifndef APP_PROFILES
#define APP_PROFILES "Termic:Profiles"
#endif
#ifndef APP_TEMP_ROOT
#define APP_TEMP_ROOT "ENV:Termic/Profiles"
#endif
#define APP_ID_SIZE 21
struct AppProfile {
    char id[APP_ID_SIZE],args[36],dir[128],env[128],projects[144],starter[160],port[48];
    char layout[160],keys[160],prompts[160],temporary[160],queue[160],messages[160],schedules[160],last[160];
};
extern struct AppProfile app_profile;
#define APP_NAMED (app_profile.id[0]!=0)
#define APP_ID (APP_NAMED?app_profile.id:"default")
#define APP_CONFIG (APP_NAMED?app_profile.dir:"Termic:Config")
#define APP_ENV (APP_NAMED?app_profile.env:"ENV:Termic")
#define APP_FILE(field,name) (APP_NAMED?app_profile.field:TERMIC_CONFIG name)

static inline int app_id(char *id,const char *name)
{
    unsigned n=0;
    if(!name || !*name)return 0;
    while(*name){
        char c=*name++;
        if(c>='A' && c<='Z')c+='a'-'A';
        if(n>=APP_ID_SIZE-1 || !((c>='a' && c<='z') ||
           (n && ((c>='0' && c<='9') || c=='-' || c=='_'))))return 0;
        id[n++]=c;
    }
    id[n]=0;return 1;
}
static inline int app_select(const char *name)
{
    struct AppProfile *a=&app_profile;
    char id[APP_ID_SIZE];
    if(!app_id(id,name))return 0;
    memset(a,0,sizeof(*a));
    if(!strcmp(id,"default"))return 1;
    strcpy(a->id,id);
    snprintf(a->args,sizeof(a->args)," --profile %s",id);
    snprintf(a->dir,sizeof(a->dir),"%s/%s",APP_PROFILES,id);
    snprintf(a->env,sizeof(a->env),"%s/%s",APP_TEMP_ROOT,id);
    snprintf(a->port,sizeof(a->port),"Termic.Schedule.1.%s",id);
    snprintf(a->projects,sizeof(a->projects),"%s/Projects",a->dir);
    snprintf(a->starter,sizeof(a->starter),"%s/Starter",a->projects);
    snprintf(a->layout,sizeof(a->layout),"%s/layout.txt",a->dir);
    snprintf(a->keys,sizeof(a->keys),"%s/keymap.json",a->dir);
    snprintf(a->prompts,sizeof(a->prompts),"%s/prompts.json",a->dir);
    snprintf(a->temporary,sizeof(a->temporary),"%s/prompts.json",a->env);
    snprintf(a->queue,sizeof(a->queue),"%s/queue.json",a->dir);
    snprintf(a->messages,sizeof(a->messages),"%s/messages.json",a->dir);
    snprintf(a->schedules,sizeof(a->schedules),"%s/schedules.json",a->dir);
    snprintf(a->last,sizeof(a->last),"%s/last-workspace",a->dir);
    return 1;
}
/* Only the front end reads the next-launch marker. Child processes always
 * receive an explicit name so preparing a switch cannot redirect a job. */
static inline int app_args(int *count,char ***args)
{
    if(*count<2 || strcmp((*args)[1],"--profile"))return 1;
    if(*count<3 || !app_select((*args)[2]))return 0;
    *args+=2;*count-=2;return 1;
}
#endif
