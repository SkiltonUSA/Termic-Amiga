/* Studio313, Dominic Skilton | 17 December 2026 | AGPL-3.0-or-later
 * Keep one task's repository links and brief in its own drawer.
 * Linking a member never moves sources or changes a Git remote. */
#ifndef TERMIC_REPOSITORY_GROUP_H
#define TERMIC_REPOSITORY_GROUP_H
#include "vendor/cJSON.h"
#include <string.h>
#include <stdlib.h>
#include <stdio.h>
#define RG_MAX 8
#define RG_BRIEF 4096
#define RG_LIMIT 32768
struct RepoGroup {
    int count,port[RG_MAX];
    char member[RG_MAX][384],brief[RG_BRIEF+1];
};

static int rg_index(const struct RepoGroup *g,const char *path)
{
    int i;
    for(i=0;i<g->count;i++)if(!strcmp(g->member[i],path))return i;
    return -1;
}

static int rg_port(struct RepoGroup *g,int i,const char *text)
{
    int j;long port;
    if(i<0 || i>=g->count || strlen(text)>5 || strspn(text,"0123456789")!=strlen(text))return 0;
    port=strtol(text,NULL,10);
    if(*text && (port<1 || port>65535))return 0;
    for(j=0;j<g->count;j++)if(j!=i && port && g->port[j]==port)return 0;
    g->port[i]=(int)port;return 1;
}

static int rg_add(struct RepoGroup *g,const char *path)
{
    size_t len=strlen(path);
    if(g->count>=RG_MAX || !len || len>=sizeof(g->member[0])-184 ||
       strspn(path,"abcdefghijklmnopqrstuvwxyzABCDEFGHIJKLMNOPQRSTUVWXYZ0123456789:/_-")!=len ||
       rg_index(g,path)>=0)return 0;
    g->port[g->count]=0;strcpy(g->member[g->count++],path);return 1;
}

static int rg_remove(struct RepoGroup *g,int i)
{
    if(i<=0 || i>=g->count)return 0;
    g->count--;
    for(;i<g->count;i++){
        strcpy(g->member[i],g->member[i+1]);g->port[i]=g->port[i+1];
    }
    return 1;
}

/* Only a known version may be rewritten. Resolve paths against the current
 * Workspace catalogue again at the point of use. */
static int rg_read(struct RepoGroup *g,const char *lead,const char *text)
{
    cJSON *doc,*items,*item,*port,*version;
    const char *path,*brief;char digits[8];int ok=0;
    memset(g,0,sizeof(*g));
    if(!text)return rg_add(g,lead);
    doc=cJSON_ParseWithOpts(text,NULL,1);
    version=cJSON_GetObjectItem(doc,"version");items=cJSON_GetObjectItem(doc,"members");
    brief=cJSON_GetStringValue(cJSON_GetObjectItem(doc,"brief"));
    if(!cJSON_IsNumber(version) || version->valuedouble!=1 || !brief ||
       strlen(brief)>RG_BRIEF || !cJSON_IsArray(items))goto done;
    cJSON_ArrayForEach(item,items){
        path=cJSON_GetStringValue(cJSON_GetObjectItem(item,"path"));
        port=cJSON_GetObjectItem(item,"port");
        if(!path || !rg_add(g,path) || !cJSON_IsNumber(port) || port->valuedouble!=port->valueint ||
           port->valueint<0 || port->valueint>65535)goto done;
        if(port->valueint){
            snprintf(digits,sizeof(digits),"%d",port->valueint);
            if(!rg_port(g,g->count-1,digits))goto done;
        }
    }
    ok=g->count && !strcmp(g->member[0],lead);
    if(ok)strcpy(g->brief,brief);
done:
    cJSON_Delete(doc);return ok;
}

static char *rg_write(const struct RepoGroup *g)
{
    cJSON *doc=cJSON_CreateObject(),*items,*item;
    int i;char *wire=NULL;
    if(!doc || !cJSON_AddNumberToObject(doc,"version",1) ||
       !cJSON_AddStringToObject(doc,"brief",g->brief))goto done;
    items=cJSON_AddArrayToObject(doc,"members");if(!items)goto done;
    for(i=0;i<g->count;i++){
        item=cJSON_CreateObject();
        if(!item || !cJSON_AddItemToArray(items,item)){cJSON_Delete(item);goto done;}
        if(!cJSON_AddStringToObject(item,"path",g->member[i]) ||
           !cJSON_AddNumberToObject(item,"port",g->port[i]))goto done;
    }
    wire=cJSON_PrintUnformatted(doc);
done:
    cJSON_Delete(doc);return wire;
}
/* Members receive the shared contract, not direct access to sibling drawers. */
static int rg_instruction(const struct RepoGroup *g,int index,const char *root,char *out,size_t size)
{
    int i,n;size_t used,len=strlen(root);
    if(index<0 || index>=g->count || !size)return 0;
    n=snprintf(out,size,"You are member %d of %d. Work only in your task copy. "
        "Report any changes needed from other members.\n",index+1,g->count);
    if(n<0 || (size_t)n>=size)return 0;
    used=n;
    for(i=0;i<g->count;i++){
        const char *name=g->member[i];
        char port[28]="";
        if(!strncmp(name,root,len) && name[len]=='/')name+=len+1;
        else {const char *leaf=strrchr(name,'/');if(leaf)name=leaf+1;}
        if(g->port[i])snprintf(port,sizeof(port)," (port %d)",g->port[i]);
        n=snprintf(out+used,size-used,"%d. %s%s%s\n",i+1,name,port,i==index?" [your task]":"");
        if(n<0 || (size_t)n>=size-used)return 0;
        used+=n;
    }
    n=snprintf(out+used,size-used,"\nShared brief\n%s",g->brief);
    return n>=0 && (size_t)n<size-used;
}
#endif
