#include "messages.h"
#include "native.h"
#include "workspace.h"
#include "vendor/cJSON.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static int message_path(const char *s)
{
    unsigned n=0;if(!s || !*s)return 0;
    while(*s){if(++n>=384 || (!isalnum((unsigned char)*s) && !strchr(":/_-",*s)))return 0;s++;}
    return 1;
}
static int message_valid(const struct Followup *m)
{
    const unsigned char *p=(const unsigned char *)m->text;
    if(!m->id || m->id>0x7fffffffUL || !message_path(m->path) || !*m->profile ||
       m->state<MESSAGE_WAITING || m->state>MESSAGE_SENT ||
       (m->kind!=0 && m->kind!=PROFILE_TINY && !profile_is_relay(m->kind)) ||
       (m->readonly!=0 && m->readonly!=1) || (m->resume!=0 && m->resume!=1))return 0;
    for(;*p;p++)if((*p<32 && *p!='\n' && *p!='\t' && *p!='\r') || *p==127)return 0;
    return *m->text!=0;
}
int message_profile_matches(const struct Followup *m,const struct AgentProfile *p)
{
    return !strcmp(m->profile,p->id) && !strcmp(m->route,p->route) && !strcmp(m->model,p->model) && m->kind==p->kind &&
           m->readonly==p->readonly && m->resume==p->resume;
}
int messages_add(struct MessageQueue *q,const char *path,const struct AgentProfile *p,const char *text)
{
    struct Followup *m;
    if(q->count>=MESSAGE_MAX || !q->next_id || q->next_id>0x7fffffffUL ||
       !message_path(path) || !profile_valid(p) || !text || strlen(text)>MESSAGE_LIMIT)return 0;
    m=q->items+q->count;memset(m,0,sizeof(*m));m->id=q->next_id;
    strcpy(m->path,path);strcpy(m->profile,p->id);strcpy(m->route,p->route);strcpy(m->model,p->model);strcpy(m->text,text);
    m->kind=p->kind;m->readonly=p->readonly;m->resume=p->resume;
    if(!message_valid(m))return 0;
    q->next_id++;q->count++;return 1;
}
int messages_remove(struct MessageQueue *q,int index)
{
    if(index<0 || index>=q->count || q->items[index].state==MESSAGE_SENDING)return 0;
    memmove(q->items+index,q->items+index+1,(q->count-index-1)*sizeof(*q->items));q->count--;return 1;
}
int messages_next(const struct MessageQueue *q)
{
    int i;if(q->paused)return -1;
    for(i=0;i<q->count;i++)if(q->items[i].state==MESSAGE_SENDING || q->items[i].state==MESSAGE_ATTENTION)return -1;
    for(i=0;i<q->count;i++)if(q->items[i].state==MESSAGE_WAITING)return i;
    return -1;
}
static cJSON *message_json(const struct Followup *m)
{
    cJSON *o=cJSON_CreateObject();if(!o || !message_valid(m)){cJSON_Delete(o);return NULL;}
    if(!cJSON_AddNumberToObject(o,"id",m->id) || !cJSON_AddStringToObject(o,"path",m->path) ||
       !cJSON_AddStringToObject(o,"route",m->route) || !cJSON_AddStringToObject(o,"profile",m->profile) || !cJSON_AddStringToObject(o,"model",m->model) ||
       !cJSON_AddStringToObject(o,"text",m->text) || !cJSON_AddNumberToObject(o,"kind",m->kind) ||
       !cJSON_AddBoolToObject(o,"readonly",m->readonly) || !cJSON_AddBoolToObject(o,"resume",m->resume) ||
       !cJSON_AddNumberToObject(o,"state",m->state)){cJSON_Delete(o);return NULL;}
    return o;
}
static int message_parse(struct Followup *m,cJSON *o)
{
    cJSON *v;memset(m,0,sizeof(*m));
#define READ_STRING(field) v=cJSON_GetObjectItem(o,#field);if(!cJSON_IsString(v) || strlen(v->valuestring)>=sizeof(m->field))return 0;strcpy(m->field,v->valuestring)
    if(cJSON_GetObjectItem(o,"route")){READ_STRING(route);}
    READ_STRING(path);READ_STRING(profile);READ_STRING(model);READ_STRING(text);
#undef READ_STRING
    v=cJSON_GetObjectItem(o,"id");if(!cJSON_IsNumber(v) || v->valuedouble<1 || v->valuedouble>0x7fffffffUL || v->valuedouble!=(unsigned long)v->valuedouble)return 0;
    m->id=(unsigned long)v->valuedouble;
    v=cJSON_GetObjectItem(o,"kind");if(!cJSON_IsNumber(v) || v->valuedouble!=v->valueint)return 0;m->kind=v->valueint;
    v=cJSON_GetObjectItem(o,"state");if(!cJSON_IsNumber(v) || v->valuedouble!=v->valueint)return 0;m->state=v->valueint;
    v=cJSON_GetObjectItem(o,"readonly");if(!cJSON_IsBool(v))return 0;m->readonly=cJSON_IsTrue(v);
    v=cJSON_GetObjectItem(o,"resume");if(!cJSON_IsBool(v))return 0;m->resume=cJSON_IsTrue(v);
    return message_valid(m);
}
int messages_save(const struct MessageQueue *q,const char *path)
{
    cJSON *root=cJSON_CreateObject(),*rows,*row;char *text=NULL;int i,ok=0;
    if(!root)return 0;
    if(q->count<0 || q->count>MESSAGE_MAX || !q->next_id || q->next_id>0x80000000UL)goto done;
    rows=cJSON_AddArrayToObject(root,"messages");
    if(!rows || !cJSON_AddNumberToObject(root,"version",1) || !cJSON_AddNumberToObject(root,"next_id",q->next_id) ||
       !cJSON_AddBoolToObject(root,"paused",q->paused))goto done;
    for(i=0;i<q->count;i++){row=message_json(q->items+i);if(!row)goto done;cJSON_AddItemToArray(rows,row);}
    text=cJSON_PrintUnformatted(root);if(text)ok=save_text(path,text,MESSAGES_LIMIT);
done:free(text);cJSON_Delete(root);return ok;
}
int messages_load(struct MessageQueue *q,const char *path)
{
    char *text=read_text(path,MESSAGES_LIMIT);cJSON *root=NULL,*rows,*row,*v;struct MessageQueue *next=NULL;
    int ok=0,i;unsigned long highest=0;
    memset(q,0,sizeof(*q));q->paused=1;q->next_id=1;
    if(!text)return 0;
    root=cJSON_ParseWithOpts(text,NULL,1);free(text);if(!root)return 0;
    next=calloc(1,sizeof(*next));if(!next)goto done;next->paused=1;
    v=cJSON_GetObjectItem(root,"version");rows=cJSON_GetObjectItem(root,"messages");
    if(!cJSON_IsNumber(v) || v->valuedouble!=1 || !cJSON_IsArray(rows) || cJSON_GetArraySize(rows)>MESSAGE_MAX)goto done;
    v=cJSON_GetObjectItem(root,"next_id");
    if(!cJSON_IsNumber(v) || v->valuedouble<1 || v->valuedouble>0x80000000UL || v->valuedouble!=(unsigned long)v->valuedouble)goto done;
    next->next_id=(unsigned long)v->valuedouble;
    cJSON_ArrayForEach(row,rows) {
        struct Followup *m=next->items+next->count;
        if(!message_parse(m,row))goto done;
        for(i=0;i<next->count;i++)if(next->items[i].id==m->id ||
            (m->state==MESSAGE_SENDING && next->items[i].state==MESSAGE_SENDING))goto done;
        if(m->id>highest)highest=m->id;
        next->count++;
    }
    if(next->next_id<=highest)goto done;
    *q=*next;ok=1;
done:free(next);cJSON_Delete(root);return ok;
}
static int message_file(char *out,const char *root,const char *name)
{
    size_t n=strlen(root);if(n+strlen(name)+2>=512)return 0;
    snprintf(out,512,"%s%s%s",root,n && root[n-1]!='/' && root[n-1]!=':'?"/":"",name);return 1;
}
int message_job_write(const char *root,const struct Followup *m)
{
    cJSON *o=message_json(m);char path[512],*text=NULL;int ok=0;
    if(o && message_file(path,root,".message.json")) {
        text=cJSON_PrintUnformatted(o);if(text)ok=save_text(path,text,MESSAGE_JOB_LIMIT);
    }
    free(text);cJSON_Delete(o);return ok;
}
int message_job_read(const char *root,struct Followup *m)
{
    char path[512],*text;cJSON *o;int ok;
    if(!message_file(path,root,".message.json"))return 0;
    text=read_text(path,MESSAGE_JOB_LIMIT);if(!text)return 0;
    o=cJSON_ParseWithOpts(text,NULL,1);free(text);ok=o && message_parse(m,o);cJSON_Delete(o);return ok;
}
int message_result_write(const char *root,unsigned long id,int result)
{
    char path[512],text[64];if(!message_file(path,root,".message-result"))return 0;
    snprintf(text,sizeof(text),"%lu %d\n",id,result);return save_text(path,text,63);
}
int message_result_read(const char *root,unsigned long id,int *result)
{
    char path[512],*text,extra;unsigned long found;int value,ok;
    if(!message_file(path,root,".message-result"))return 0;
    text=read_text(path,63);if(!text)return 0;
    ok=sscanf(text,"%lu %d %c",&found,&value,&extra)==2 && found==id && value>=0 && value<=255;
    if(ok)*result=value;
    free(text);return ok;
}
