/* Studio313, Dominic Skilton - 2026-12-08
 * - Store explicit schedules and durable run claims.
 * - Calculate local-calendar slots without a background disk-polling circus.
 * Licence: AGPL-3.0-or-later; see LICENSE. */
#ifndef TERMIC_SCHEDULE_H
#define TERMIC_SCHEDULE_H
#include "native.h"
#include "workspace.h"
#include "vendor/cJSON.h"
#include <ctype.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define SCHEDULE_MAX 16
#define SCHEDULE_LIMIT 196608UL
#define SCHEDULE_LAST 0xffffffffUL
/* Seconds since 1978-01-01, interpreted in the Amiga's local clock. */
enum {SCHED_ONCE,SCHED_DAILY,SCHED_WEEKDAYS,SCHED_WEEKLY,SCHED_HOURLY};
enum {SCHED_AGENT,SCHED_BUILD,SCHED_MESSAGE};
enum {SCHED_READY,SCHED_RUNNING,SCHED_DONE,SCHED_ATTENTION};
struct Schedule {
 unsigned long id,due,claimed,message_id,runs;
 char name[80],source[384],workspace[384],profile[32],instruction[4097],last_path[384];
 int repeat,action,enabled,state,result;
};
struct Schedules {struct Schedule items[SCHEDULE_MAX];int count;unsigned long next_id;};
static int schedule_leap(int year){return !(year%4) && ((year%100) || !(year%400));}
static int schedule_month(int year,int month)
{static const int days[]={31,28,31,30,31,30,31,31,30,31,30,31};return days[month-1]+(month==2 && schedule_leap(year));}
static inline int schedule_parse_time(const char *text,unsigned long *seconds)
{
 int year,month,day,hour,minute,y,m,i;unsigned long days=0;
 if(strlen(text)!=16 || text[4]!='-' || text[7]!='-' || text[10]!=' ' || text[13]!=':')return 0;
 for(i=0;i<16;i++)if(i!=4 && i!=7 && i!=10 && i!=13 && (text[i]<'0' || text[i]>'9'))return 0;
 year=atoi(text);month=atoi(text+5);day=atoi(text+8);hour=atoi(text+11);minute=atoi(text+14);
 if(year<1978 || year>2099 || month<1 || month>12 || day<1 || day>schedule_month(year,month) ||
    hour<0 || hour>23 || minute<0 || minute>59)return 0;
 for(y=1978;y<year;y++)days+=365+schedule_leap(y);
 for(m=1;m<month;m++)days+=schedule_month(year,m);
 *seconds=(days+day-1)*86400UL+hour*3600UL+minute*60UL;return 1;
}
static void schedule_format_time(unsigned long seconds,char *text)
{
 unsigned long days=seconds/86400UL;int year=1978,month=1,n;
 while(days>=(unsigned)(n=365+schedule_leap(year))){days-=n;year++;}
 while(days>=(unsigned)(n=schedule_month(year,month))){days-=n;month++;}
 snprintf(text,24,"%04d-%02d-%02lu %02lu:%02lu",year,month,days+1,(seconds%86400UL)/3600,(seconds%3600UL)/60);
}
static unsigned long schedule_after(unsigned long slot,int repeat,unsigned long now)
{
 unsigned long step,next,skip;
 if(repeat==SCHED_ONCE)return 0;
 step=repeat==SCHED_HOURLY?3600UL:repeat==SCHED_WEEKLY?604800UL:86400UL;
 skip=now>=slot?(now-slot)/step+1:1;
 if(skip>(SCHEDULE_LAST-slot)/step)return 0;next=slot+skip*step;
 if(repeat==SCHED_WEEKDAYS)while(next/86400UL%7==0 || next/86400UL%7==6){
  if(next>SCHEDULE_LAST-86400UL)return 0;next+=86400UL;
 }
 return next;
}
static int schedule_path(const char *s)
{
 unsigned n=0;if(!s || !*s)return 0;
 for(;*s;s++)if(++n>=384 || (!isalnum((unsigned char)*s) && !strchr(":/_-",*s)))return 0;
 return 1;
}
static int schedule_valid(const struct Schedule *s)
{
 const unsigned char *p;
 if(!s->id || s->id>1000000000UL || !*s->name || !schedule_path(s->source) || !schedule_path(s->workspace) ||
    s->repeat<SCHED_ONCE || s->repeat>SCHED_HOURLY || s->action<SCHED_AGENT || s->action>SCHED_MESSAGE ||
    s->state<SCHED_READY || s->state>SCHED_ATTENTION || (s->enabled!=0 && s->enabled!=1) ||
    (s->enabled && (!s->due || s->due<=s->claimed)) || (s->state==SCHED_RUNNING && (!s->claimed || !*s->last_path)) ||
    (*s->last_path && !schedule_path(s->last_path)) || s->message_id>0x7fffffffUL || s->result<0 || s->result>255)return 0;
 if(s->action!=SCHED_BUILD && (!*s->profile || !*s->instruction))return 0;
 for(p=(const unsigned char *)s->name;*p;p++)if(*p<32 || *p==127)return 0;
 for(p=(const unsigned char *)s->profile;*p;p++)if(!isalnum(*p) && *p!='_' && *p!='-')return 0;
 for(p=(const unsigned char *)s->instruction;*p;p++)if((*p<32 && *p!='\n' && *p!='\r' && *p!='\t') || *p==127)return 0;
 return 1;
}
static int schedule_due(const struct Schedule *s,unsigned long now)
{return s->enabled && s->state!=SCHED_RUNNING && s->state!=SCHED_ATTENTION && s->due && s->due<=now && s->due>s->claimed;}
static inline int schedule_claim(struct Schedule *s,unsigned long now,const char *path)
{
 if(!schedule_due(s,now) || !schedule_path(path))return 0;
 s->claimed=s->due;s->due=schedule_after(s->due,s->repeat,now);if(!s->due)s->enabled=0;
 strcpy(s->last_path,path);s->state=SCHED_RUNNING;s->result=0;s->message_id=0;s->runs++;return 1;
}
static inline void schedule_finish(struct Schedule *s,int result)
{s->result=result;s->state=result?SCHED_ATTENTION:SCHED_DONE;if(result)s->enabled=0;}
static cJSON *schedule_json(const struct Schedule *s)
{
 cJSON *o=cJSON_CreateObject();if(!o || !schedule_valid(s)){cJSON_Delete(o);return NULL;}
#define SCHED_STRING(f) if(!cJSON_AddStringToObject(o,#f,s->f))goto fail
#define SCHED_NUMBER(f) if(!cJSON_AddNumberToObject(o,#f,s->f))goto fail
 SCHED_STRING(name);SCHED_STRING(source);SCHED_STRING(workspace);SCHED_STRING(profile);SCHED_STRING(instruction);SCHED_STRING(last_path);
 SCHED_NUMBER(id);SCHED_NUMBER(due);SCHED_NUMBER(claimed);SCHED_NUMBER(message_id);SCHED_NUMBER(runs);
 SCHED_NUMBER(repeat);SCHED_NUMBER(action);SCHED_NUMBER(enabled);SCHED_NUMBER(state);SCHED_NUMBER(result);
#undef SCHED_STRING
#undef SCHED_NUMBER
 return o;
fail:cJSON_Delete(o);return NULL;
}
/* The classic runtime can convert a double through signed LONG even when
 * the destination is unsigned. Split at 2^31 so later Amiga dates survive. */
static int schedule_unsigned(const cJSON *v,unsigned long *number)
{
 double small;
 unsigned long high=0,low;
 if(!cJSON_IsNumber(v) || !(v->valuedouble>=0 && v->valuedouble<=4294967295.0))return 0;
 small=v->valuedouble;
 if(small>=2147483648.0){small-=2147483648.0;high=0x80000000UL;}
 low=(unsigned long)(long)small;
 if((double)(long)low!=small)return 0;
 *number=high+low;return 1;
}
static int schedule_decode(struct Schedule *s,const cJSON *o)
{
 cJSON *v;unsigned long number;memset(s,0,sizeof(*s));if(!cJSON_IsObject(o))return 0;
#define SCHED_STRING(f) v=cJSON_GetObjectItemCaseSensitive(o,#f);if(!cJSON_IsString(v) || strlen(v->valuestring)>=sizeof(s->f))return 0;strcpy(s->f,v->valuestring)
#define SCHED_NUMBER(f,max) v=cJSON_GetObjectItemCaseSensitive(o,#f);if(!schedule_unsigned(v,&number) || number>max)return 0;s->f=number
 SCHED_STRING(name);SCHED_STRING(source);SCHED_STRING(workspace);SCHED_STRING(profile);SCHED_STRING(instruction);SCHED_STRING(last_path);
 SCHED_NUMBER(id,1000000000UL);SCHED_NUMBER(due,SCHEDULE_LAST);SCHED_NUMBER(claimed,SCHEDULE_LAST);
 SCHED_NUMBER(message_id,0x7fffffffUL);SCHED_NUMBER(runs,SCHEDULE_LAST);
 SCHED_NUMBER(repeat,SCHED_HOURLY);SCHED_NUMBER(action,SCHED_MESSAGE);SCHED_NUMBER(enabled,1);SCHED_NUMBER(state,SCHED_ATTENTION);SCHED_NUMBER(result,255);
#undef SCHED_STRING
#undef SCHED_NUMBER
 return schedule_valid(s);
}
static inline int schedules_save(const struct Schedules *s,const char *path)
{
 cJSON *root=cJSON_CreateObject(),*rows,*row;char *text=NULL;int i,ok=0;
 if(!root)return 0;
 if(s->count<0 || s->count>SCHEDULE_MAX || !s->next_id || s->next_id>1000000001UL)goto done;
 rows=cJSON_AddArrayToObject(root,"items");if(!rows || !cJSON_AddNumberToObject(root,"version",1) || !cJSON_AddNumberToObject(root,"next_id",s->next_id))goto done;
 for(i=0;i<s->count;i++){row=schedule_json(s->items+i);if(!row)goto done;cJSON_AddItemToArray(rows,row);}
 text=cJSON_PrintUnformatted(root);if(text)ok=save_text(path,text,SCHEDULE_LIMIT);
done:free(text);cJSON_Delete(root);return ok;
}
static int schedules_load(struct Schedules *s,const char *path)
{
 char *text=read_text(path,SCHEDULE_LIMIT);cJSON *root,*rows,*v,*row;struct Schedules *next;int ok=0,i;
 memset(s,0,sizeof(*s));s->next_id=1;if(!text)return 0;
 root=cJSON_ParseWithOpts(text,NULL,1);free(text);if(!root)return 0;
 next=calloc(1,sizeof(*next));if(!next){cJSON_Delete(root);return 0;}
 v=cJSON_GetObjectItemCaseSensitive(root,"version");rows=cJSON_GetObjectItemCaseSensitive(root,"items");
 if(!cJSON_IsNumber(v) || v->valuedouble!=1 || !cJSON_IsArray(rows) || cJSON_GetArraySize(rows)>SCHEDULE_MAX)goto done;
 v=cJSON_GetObjectItemCaseSensitive(root,"next_id");
 if(!cJSON_IsNumber(v) || v->valuedouble<1 || v->valuedouble>1000000001UL || v->valuedouble!=(unsigned long)v->valuedouble)goto done;
 next->next_id=(unsigned long)v->valuedouble;
 cJSON_ArrayForEach(row,rows){
  struct Schedule *item=next->items+next->count;
  if(!schedule_decode(item,row) || item->id>=next->next_id)goto done;
  for(i=0;i<next->count;i++)if(next->items[i].id==item->id)goto done;
  next->count++;
 }
 *s=*next;ok=1;
done:free(next);cJSON_Delete(root);return ok;
}
#endif
