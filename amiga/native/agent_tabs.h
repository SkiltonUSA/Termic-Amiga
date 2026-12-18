/* Studio313, Dominic Skilton
 * - Keep one small set of related task tabs in memory.
 * - Use independent task drawers so agents never share writable sources.
 * Licence: AGPL-3.0-or-later. */
#ifndef TERMIC_AGENT_TABS_H
#define TERMIC_AGENT_TABS_H
#include <string.h>
#include <stdio.h>
#define AGENT_TAB_COUNT 4
struct AgentTab {char path[384],title[120];};
struct AgentTabs {struct AgentTab items[AGENT_TAB_COUNT];int count;};
static int agent_tab_find(const struct AgentTabs *group,const char *path)
{
    int i;
    for(i=0;i<group->count;i++)if(!strcmp(path,group->items[i].path))return i;
    return -1;
}
static void agent_tab_link(struct AgentTabs *group,const char *path,const char *title,int keep)
{
    int i=agent_tab_find(group,path);
    if(i<0) {
        if(group->count==AGENT_TAB_COUNT) {
            /* Leave the source tab in place when creating another child. */
            int remove=keep==0 ? 1 : 0;
            group->count--;
            memmove(group->items+remove,group->items+remove+1,
                    (group->count-remove)*sizeof(*group->items));
        }
        i=group->count++;
        strcpy(group->items[i].path,path);
    }
    snprintf(group->items[i].title,sizeof(group->items[i].title),"%s",title);
}
static const char *agent_parent_key(const char *project_path,const char *task_path)
{
    size_t n=strlen(project_path);
    if(!n || strncmp(project_path,task_path,n))return NULL;
    if(!task_path[n])return ".";
    if(strncmp(task_path+n,"/Tasks/",7))return NULL;
    return task_path+n+1;
}
/* A parent reference is a Workspace-relative key, never a path to open.
 * Selection must resolve through the scanned list of real task drawers. */
static int agent_parent_index(const char *key,char paths[][384],int count)
{
    int i;
    size_t n;
    if(!key || !count)return -1;
    if(!strcmp(key,"."))return 0;
    if(strncmp(key,"Tasks/",6) || !key[6] || strpbrk(key+6,":/\\") || key[6]=='.')return -1;
    n=strlen(paths[0]);
    for(i=1;i<count;i++)
        if(!strncmp(paths[i],paths[0],n) && paths[i][n]=='/' && !strcmp(paths[i]+n+1,key))return i;
    return -1;
}
#endif
