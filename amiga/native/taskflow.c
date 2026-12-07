#include "taskflow.h"
#include "native.h"
#include "workspace.h"
#include "vendor/cJSON.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
static int valid_path(const char *p)
{
    unsigned n=0;
    if(!p || !*p)return 0;
    while(*p) {if(++n>=FLOW_PATH || (!isalnum((unsigned char)*p) && !strchr(":/_-",*p)))return 0;p++;}
    return 1;
}
int flow_find(const struct TaskFlow *f,const char *path)
{
    int i;for(i=0;i<f->count;i++)if(f->items[i].state<=FLOW_RUNNING && !strcmp(f->items[i].path,path))return i;
    return -1;
}
int flow_add(struct TaskFlow *f,const char *path,int build)
{
    struct FlowItem *item;
    if(!valid_path(path) || f->count>=FLOW_MAX || flow_find(f,path)>=0)return 0;
    item=&f->items[f->count++];memset(item,0,sizeof(*item));strcpy(item->path,path);item->build=!!build;item->state=FLOW_QUEUED;return 1;
}
int flow_move(struct TaskFlow *f,int index,int direction)
{
    struct FlowItem temp;int other=index+direction;
    if((direction!=1 && direction!=-1) || index<0 || index>=f->count || other<0 || other>=f->count ||
       f->items[index].state!=FLOW_QUEUED || f->items[other].state!=FLOW_QUEUED)return 0;
    temp=f->items[index];f->items[index]=f->items[other];f->items[other]=temp;return 1;
}
int flow_remove(struct TaskFlow *f,int index)
{
    if(index<0 || index>=f->count || f->items[index].state==FLOW_RUNNING)return 0;
    memmove(f->items+index,f->items+index+1,(f->count-index-1)*sizeof(f->items[0]));f->count--;return 1;
}
int flow_next(const struct TaskFlow *f)
{
    int i,running=0,limit=f->parallel>=1 && f->parallel<=4?f->parallel:1;
    if(f->paused)return -1;
    for(i=0;i<f->count;i++)if(f->items[i].state==FLOW_RUNNING)running++;
    if(running>=limit)return -1;
    for(i=0;i<f->count;i++)if(f->items[i].state==FLOW_QUEUED)return i;
    return -1;
}
int flow_race_id(const struct TaskFlow *f)
{
    int i,max=0;for(i=0;i<f->count;i++)if(f->items[i].race>max)max=f->items[i].race;
    return max<1000000000?max+1:0;
}
void flow_finish(struct TaskFlow *f,const char *path,int result)
{
    int i=flow_find(f,path),n,remaining=0;struct FlowItem *item;
    if(i<0 || f->items[i].state!=FLOW_RUNNING)return;
    item=&f->items[i];
    if(item->stop_requested){item->state=FLOW_CANCELLED;return;}
    item->state=result?FLOW_ATTENTION:FLOW_COMPLETE;
    if(!item->race){if(result)f->paused=1;return;}
    for(n=0;n<f->count;n++)if(n!=i && f->items[n].race==item->race) {
        struct FlowItem *other=&f->items[n];
        if(!result) {
            if(other->state==FLOW_QUEUED)other->state=FLOW_CANCELLED;
            if(other->state==FLOW_RUNNING)other->stop_requested=1;
        }
        if(other->state==FLOW_QUEUED || other->state==FLOW_RUNNING || other->state==FLOW_COMPLETE)remaining=1;
    }
    /* A failed contender must not prevent its siblings from finishing. */
    if(result && !remaining)f->paused=1;
}
int flow_save(const struct TaskFlow *f,const char *path)
{
    cJSON *root=cJSON_CreateObject(),*items;char *text=NULL;int i,ok=0,version=1;
    if(!root)return 0;
    for(i=0;i<f->count;i++)if(f->items[i].race)version=2;
    items=cJSON_AddArrayToObject(root,"items");
    if(!items || !cJSON_AddNumberToObject(root,"version",version) ||
       !cJSON_AddBoolToObject(root,"paused",f->paused) ||
       !cJSON_AddNumberToObject(root,"parallel",f->parallel>=1 && f->parallel<=4?f->parallel:1))goto done;
    for(i=0;i<f->count;i++) {
        cJSON *item=cJSON_CreateObject();if(!item)goto done;
        cJSON_AddItemToArray(items,item);
        if(!cJSON_AddStringToObject(item,"path",f->items[i].path) ||
           !cJSON_AddBoolToObject(item,"build",f->items[i].build) ||
           !cJSON_AddNumberToObject(item,"state",f->items[i].state) ||
           !cJSON_AddNumberToObject(item,"race",f->items[i].race) ||
           !cJSON_AddBoolToObject(item,"stop_requested",f->items[i].stop_requested))goto done;
    }
    text=cJSON_PrintUnformatted(root);
    if(text)ok=save_text(path,text,65536);
done:free(text);cJSON_Delete(root);return ok;
}
int flow_load(struct TaskFlow *f,const char *path)
{
    char *text=read_text(path,65536);const char *end; cJSON *root,*items,*item,*v;struct TaskFlow *next;int ok=0,i,version;
    memset(f,0,sizeof(*f));f->paused=1;f->parallel=1;
    if(!text)return 0;
    root=cJSON_ParseWithOpts(text,&end,1);free(text);if(!root)return 0;
    next=calloc(1,sizeof(*next));if(!next){cJSON_Delete(root);return 0;}
    v=cJSON_GetObjectItem(root,"version");items=cJSON_GetObjectItem(root,"items");
    if(!cJSON_IsNumber(v) || (v->valuedouble!=1 && v->valuedouble!=2) || !cJSON_IsArray(items) || cJSON_GetArraySize(items)>FLOW_MAX)goto done;
    version=v->valueint;
    next->parallel=1;
    v=cJSON_GetObjectItem(root,"parallel");
    if(v) {
        if(!cJSON_IsNumber(v) || v->valuedouble!=v->valueint || v->valueint<1 || v->valueint>4)goto done;
        next->parallel=v->valueint;
    }
    next->paused=1; /* Restart never silently resumes pending or uncertain work. */
    cJSON_ArrayForEach(item,items) {
        struct FlowItem *row=&next->items[next->count];
        cJSON *p=cJSON_GetObjectItem(item,"path"),*b=cJSON_GetObjectItem(item,"build"),*s=cJSON_GetObjectItem(item,"state");
        if(!cJSON_IsString(p) || !valid_path(p->valuestring) || !cJSON_IsBool(b) || !cJSON_IsNumber(s) ||
           s->valuedouble!=s->valueint || s->valueint<0 || s->valueint>FLOW_CANCELLED)goto done;
        if(s->valueint<=FLOW_RUNNING)for(i=0;i<next->count;i++)
            if(next->items[i].state<=FLOW_RUNNING && !strcmp(next->items[i].path,p->valuestring))goto done;
        if(version==2) {
            cJSON *r=cJSON_GetObjectItem(item,"race"),*stop=cJSON_GetObjectItem(item,"stop_requested");
            if(!cJSON_IsNumber(r) || r->valuedouble!=r->valueint || r->valueint<0 || r->valueint>1000000000 || !cJSON_IsBool(stop))goto done;
            row->race=r->valueint;row->stop_requested=cJSON_IsTrue(stop);
            if(row->stop_requested && (!row->race || (s->valueint!=FLOW_RUNNING && s->valueint!=FLOW_CANCELLED)))goto done;
        }
        strcpy(row->path,p->valuestring);row->build=cJSON_IsTrue(b);row->state=s->valueint;next->count++;
    }
    *f=*next;ok=1;
done:free(next);cJSON_Delete(root);return ok;
}
int board_column(const char *state,int running,int queued)
{
    if(running)return BOARD_WORKING;
    if(queued)return BOARD_BACKLOG;
    if(!state)return BOARD_BACKLOG;
    if(!strcmp(state,"Archived"))return BOARD_ARCHIVED;
    if(!strcmp(state,"Needs attention") || !strcmp(state,"Running"))return BOARD_ATTENTION;
    if(!strcmp(state,"Review"))return BOARD_REVIEW;
    if(!strcmp(state,"Done"))return BOARD_DONE;
    return BOARD_BACKLOG;
}

/* Working describes a live worker and cannot be assigned by dragging. */
const char *board_drop_state(int column,int reserved)
{
    static const char *states[]={"Ready","Needs attention",NULL,"Review","Done","Archived"};
    return !reserved && column>=0 && column<6?states[column]:NULL;
}
