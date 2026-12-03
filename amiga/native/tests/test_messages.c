#include "messages.h"
#include "native.h"
#include "workspace.h"
#include "vendor/cJSON.h"
#include <assert.h>
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
static struct MessageQueue q,loaded;
static struct AgentProfiles profiles;
static int allocations;
static void *limited_alloc(size_t size) {return allocations-- > 0?malloc(size):NULL;}
int main(void)
{
    struct AgentProfile p;char *text,full[MESSAGE_LIMIT+2];int i,rc;
    profiles_defaults(&profiles);p=profiles.items[2];
    assert(!messages_load(&q,"absent.json") && q.paused && q.next_id==1);
    assert(messages_add(&q,"DH0:Projects/Test",&p,"/read main.c"));
    assert(messages_add(&q,"DH0:Projects/Test",&p,"Second message"));
    assert(q.items[0].id==1 && q.items[1].id==2 && messages_next(&q)<0);
    q.paused=0;assert(messages_next(&q)==0);q.items[0].state=MESSAGE_SENDING;
    assert(messages_next(&q)<0 && !messages_remove(&q,0));
    assert(messages_save(&q,"messages.json") && messages_load(&loaded,"messages.json"));
    assert(loaded.paused && loaded.items[0].state==MESSAGE_SENDING && loaded.next_id==3);
    q.items[0].state=MESSAGE_ATTENTION;assert(messages_next(&q)<0);
    assert(messages_remove(&q,0) && messages_next(&q)==0 && q.items[0].id==2);
    assert(message_profile_matches(q.items,&p));p.readonly=0;assert(!message_profile_matches(q.items,&p));p=profiles.items[2];
    assert(!messages_add(&q,"DH0:../Escape",&p,"hello"));
    assert(!messages_add(&q,"DH0:Project",&p,""));
    assert(!messages_add(&q,"DH0:Project",&p,"bad\033text"));
    assert(!messages_add(&q,"DH0:Project",profiles.items+1,"CLI command"));
    memset(full,'\\',MESSAGE_LIMIT);full[MESSAGE_LIMIT]=0;
    for(i=q.count;i<MESSAGE_MAX;i++)assert(messages_add(&q,"DH0:Projects/Test",&p,full));
    assert(!messages_add(&q,"DH0:Projects/Test",&p,"full"));
    assert(messages_save(&q,"messages.json") && messages_load(&loaded,"messages.json") && loaded.count==MESSAGE_MAX);
    assert(message_job_write("",q.items+1) && message_job_read("",loaded.items));
    assert(!strcmp(loaded.items[0].text,full));
    assert(message_result_write("",2,20) && message_result_read("",2,&rc) && rc==20);
    assert(!message_result_read("",3,&rc));
    assert(save_text(".message-result","2 0 trailing",63) && !message_result_read("",2,&rc));
    assert(save_text(".message-result","2 999",63) && !message_result_read("",2,&rc));
    assert(!messages_save(&q,"missing/messages.json"));
    for(i=0;i<40;i++) {
        cJSON_Hooks hooks={limited_alloc,free};
        assert(save_text("messages.json","kept",MESSAGES_LIMIT));allocations=i;cJSON_InitHooks(&hooks);
        if(!messages_save(&q,"messages.json")) {text=read_text("messages.json",MESSAGES_LIMIT);assert(text && !strcmp(text,"kept"));free(text);}
        cJSON_InitHooks(NULL);
    }
    assert(messages_save(&q,"messages.json"));
    text=read_text("messages.json",MESSAGES_LIMIT);
    {cJSON *root=cJSON_Parse(text),*rows=cJSON_GetObjectItem(root,"messages"),*id;
     char *bad;free(text);id=cJSON_GetObjectItem(cJSON_GetArrayItem(rows,1),"id");cJSON_SetNumberValue(id,2);
     bad=cJSON_PrintUnformatted(root);assert(save_text("bad.json",bad,MESSAGES_LIMIT));free(bad);cJSON_Delete(root);
     assert(!messages_load(&loaded,"bad.json") && loaded.paused && !loaded.count);}
    assert(save_text("bad.json","{\"version\":1,\"next_id\":1,\"messages\":[]} trailing",MESSAGES_LIMIT));
    assert(!messages_load(&loaded,"bad.json"));
    q.count=0;q.next_id=0x7fffffffUL;
    full[MESSAGE_LIMIT]='a';full[MESSAGE_LIMIT+1]=0;assert(!messages_add(&q,"DH0:Projects/Test",&p,full));
    assert(messages_add(&q,"DH0:Projects/Test",&p,"final"));
    assert(!messages_add(&q,"DH0:Projects/Test",&p,"overflow"));
    assert(messages_save(&q,"messages.json") && messages_load(&loaded,"messages.json") && loaded.next_id==0x80000000UL);
    assert(save_text("task.txt","Original instructions",8192));
    set_task_prompt("Follow-up only");text=read_task_prompt();assert(text && !strcmp(text,"Follow-up only"));free(text);
    set_task_prompt(NULL);text=read_task_prompt();assert(text && !strcmp(text,"Original instructions"));free(text);
    assert(save_text("agent-profile","tiny",31));profile_select_override("openai");assert(profile_selected(&profiles)==0);
    profile_select_override(NULL);assert(profile_selected(&profiles)==2);
    puts("Follow-up FIFO, interruption, receipts, limits, persistence and unchanged instructions passed.");return 0;
}
