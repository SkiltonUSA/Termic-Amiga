#include "profiles.h"
#include "native.h"
#include "workspace.h"
#include "vendor/cJSON.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(void)
{
    struct AgentProfiles *p = calloc(1, sizeof(*p)), *q = calloc(1, sizeof(*q));
    char *json, *key, command[1200];
    int n;
    assert(p && q);
    profiles_defaults(p);
    assert(save_text("agent-profile","openai",31));
    assert(save_text(".agent-model.json","{\"profile\":\"openai\",\"model\":\"fixture-custom\"}",512));
    assert(profile_selected(p)==0 && !strcmp(p->items[0].model,"fixture-custom"));
    assert(profile_workspace_model(&p->items[2]) && !strcmp(p->items[2].model,"tiny-2.1"));
    assert(save_text(".agent-model.json","{\"profile\":\"openai\",\"model\":\"bad model\"}",512));
    assert(profile_selected(p)==-1 && !strcmp(p->items[0].model,"fixture-custom"));
    assert(save_text(".agent-model.json","{\"profile\":\"tiny\",\"model\":\"other\"}",512));
    assert(!profile_workspace_model(&p->items[2]));
    assert(save_text(".agent-model.json","broken",512));assert(!profile_workspace_model(&p->items[0]));
    memset(command,'x',600);command[600]=0;assert(save_text(".agent-model.json",command,700));
    assert(!profile_workspace_model(&p->items[0]));
    remove(".agent-model.json");remove(".agent-model.json.bak");remove("agent-profile");remove("agent-profile.bak");
    profiles_defaults(p);n=profile_add(p,5,-1);
    strcpy(p->items[n].model,"fixture-model");strcpy(p->items[n].instructions,"Use C89.\nExplain the tests.");
    assert(profile_preset(&p->items[n],0) && p->items[n].readonly && p->items[n].effort==1);
    assert(profile_preset(&p->items[n],2) && !p->items[n].readonly && p->items[n].steps==32 && p->items[n].effort==3);
    assert(!strcmp(p->items[n].model,"fixture-model"));
    assert(!profile_preset(&p->items[2],1));assert(!profile_preset(&p->items[n],3));
    p->items[n].fork=1;p->items[n].advice=1;
    strcpy(p->items[n].before_hook,"hooks/prepare.rexx");strcpy(p->items[n].after_hook,"hooks/verify.py");
    json=profiles_json(p);assert(json && profiles_parse(q,json));free(json);
    assert(q->items[n].fork && q->items[n].advice);
    assert(!strcmp(q->items[n].before_hook,"hooks/prepare.rexx") && !strcmp(q->items[n].after_hook,"hooks/verify.py"));
    assert(!strcmp(p->items[n].instructions,q->items[n].instructions));
    key=profile_instructions(&q->items[n],"Base tools.");assert(key && strstr(key,"Base tools.") && strstr(key,"Use C89."));free(key);
    strcpy(p->items[2].instructions,"ignored");key=profile_instructions(&p->items[2],"Base");assert(key && !strcmp(key,"Base"));free(key);
    p->items[n].instructions[0]=27;assert(!profile_valid(&p->items[n]));

    profiles_defaults(p);n=profile_add(p,5,-1);p->items[n].effort=6;
    json=profiles_json(p);assert(json && profiles_parse(q,json));free(json);
    assert(q->items[n].effort==6 && !strcmp(profile_effort(6),"ultra"));
    p->items[n].kind=6;assert(!profile_valid(&p->items[n]));
    p->items[n].effort=5;assert(profile_valid(&p->items[n]));
    p->items[n].kind=7;assert(!profile_valid(&p->items[n]));
    profiles_defaults(p);json=profiles_json(p);
    {cJSON *root=cJSON_Parse(json),*row;free(json);
     cJSON_ArrayForEach(row,cJSON_GetObjectItem(root,"profiles")){cJSON_DeleteItemFromObject(row,"effort");cJSON_DeleteItemFromObject(row,"instructions");cJSON_DeleteItemFromObject(row,"before_hook");cJSON_DeleteItemFromObject(row,"after_hook");cJSON_DeleteItemFromObject(row,"fork");cJSON_DeleteItemFromObject(row,"advice");}
     json=cJSON_PrintUnformatted(root);cJSON_Delete(root);
     assert(profiles_parse(q,json) && q->items[0].effort==0 && !q->items[0].fork && !q->items[0].advice && !*q->items[0].instructions);free(json);}
    profiles_defaults(p);
    assert(p->count == 3);
    assert(!profile_remove(p, 0));
    assert(!profile_remove(p, 2));
    assert(profile_selected(p)==2 && p->items[2].kind==PROFILE_TINY);
    assert(!profile_command(&p->items[2],1,1,command,sizeof(command)));
    n = profile_add(p, 0, 0);
    strcpy(p->items[n].model, "fixture-model");
    strcpy(p->items[n].name, "Fixture account");
    p->items[n].readonly = 1;
    json = profiles_json(p);
    assert(json && profiles_parse(q, json));
    free(json);
    assert(q->count == 4 && q->items[3].readonly &&
           !strcmp(q->items[3].model, "fixture-model"));
    assert(!profiles_parse(q, "{\"version\":99,\"profiles\":[]}"));
    assert(q->count == 4);
    strcpy(p->items[n].id, "../api-key");
    assert(!profiles_json(p));
    strcpy(p->items[n].id, "custom-1");
    strcpy(p->items[n].env, "VALID=one\nNEXT=two words");
    assert(profile_valid(&p->items[n]));
    strcpy(p->items[n].env, "BAD-NAME=oops");
    assert(!profile_valid(&p->items[n]));
    *p->items[n].env = 0;
    assert(save_text("Config/key-custom-1", "fixture-key", 512));
    key = profile_key(&p->items[n]);
    assert(key && !strcmp(key, "fixture-key"));
    free(key);
    n = profile_add(p, 0, n);
    key = profile_key(&p->items[n]);
    assert(!key); /* copy has independent credential */
    assert(profile_remove(p, n));
    strcpy(p->items[1].args, "FROM S:fixture");
    strcpy(p->items[1].yolo, "FORCE");
    strcpy(p->items[1].resume_args, "RESUME");
    assert(profile_command(&p->items[1], 0, 0, command, sizeof(command)) &&
           !strstr(command, "FORCE"));
    assert(profile_command(&p->items[1], 1, 1, command, sizeof(command)) &&
           strstr(command, "FORCE RESUME"));
    assert(!profile_command(&p->items[1], 1, 1, command, 8));
    strcpy(p->items[1].command, "C:Echo\nDelete");
    assert(!profile_command(&p->items[1], 0, 0, command, sizeof(command)));
    profiles_defaults(p);
    json = profiles_json(p);
    assert(save_text("Config/agents.json", json, PROFILE_LIMIT));
    free(json);
    assert(profiles_load(q) && q->count == 3);
    /* Existing two-profile registries gain Tiny without changing their IDs. */
    p->count=2;json=profiles_json(p);assert(json);
    assert(save_text("Config/agents.json",json,PROFILE_LIMIT));free(json);
    assert(profiles_load(q) && q->count==3 && profile_find(q,"tiny")==2);
    assert(profile_selected(q)==2);
    assert(save_text("agent-profile","openai",31));assert(profile_selected(q)==0);
    assert(remove("agent-profile")==0);
    assert(save_text("Env/agents.json", "broken", 32));
    assert(!profiles_load(q));
    profiles_defaults(p);
    n=profile_add(p,3,-1);
    assert(profile_valid(&p->items[n]) && !strcmp(p->items[n].command,"SYS:Rexxc/RX"));
    assert(profile_command(&p->items[n],0,0,command,sizeof(command)) && strstr(command,"hello.rexx"));
    n=profile_add(p,4,-1);
    assert(profile_valid(&p->items[n]) && strstr(p->items[n].command,"MicroPython/micropython"));
    json=profiles_json(p);assert(json && profiles_parse(q,json) && q->items[n].kind==4);free(json);
    assert(script_command(3,"scripts/demo.rexx argument",command,sizeof(command)) && strstr(command,"SYS:Rexxc/RX"));
    assert(script_command(4,"-c *\"print(42)*\"",command,sizeof(command)) && strstr(command,"MicroPython/micropython"));
    assert(!script_command(4,"",command,sizeof(command)));
    assert(!script_command(4,"demo.py\nDelete",command,sizeof(command)));
    assert(!script_command(4,"demo.py",command,8));
    assert(!script_command(0,"demo.py",command,sizeof(command)));
    n=profile_add(p,5,-1);
    assert(profile_valid(&p->items[n]) && !strcmp(p->items[n].name,"Codex on Mac"));
    assert(!profile_command(&p->items[n],0,0,command,sizeof(command)));
    json=profiles_json(p);assert(json && profiles_parse(q,json) && q->items[n].kind==5);free(json);
    strcpy(p->items[n].route,"personal");
    json=profiles_json(p);assert(json && profiles_parse(q,json) && !strcmp(q->items[n].route,"personal"));free(json);
    profile_session(&p->items[n],command);
    strcpy(p->items[n].route,"work");
    {char other[96];profile_session(&p->items[n],other);assert(strcmp(command,other));}
    strcpy(p->items[n].route,"../escape");assert(!profile_valid(&p->items[n]));p->items[n].route[0]=0;
    n=profile_add(p,6,-1);
    assert(profile_valid(&p->items[n]) && !strcmp(p->items[n].name,"Claude on Mac"));
    strcpy(p->items[n].model,"sonnet");
    assert(!profile_command(&p->items[n],0,0,command,sizeof(command)));
    profile_session(&p->items[n],command);assert(strstr(command,"session-6-")==command);
    n=profile_add(p,7,-1);
    assert(profile_valid(&p->items[n]) && !strcmp(p->items[n].name,"Cursor on Mac"));
    strcpy(p->items[n].model,"auto");
    profile_session(&p->items[n],command);assert(strstr(command,"session-7-")==command);
    json=profiles_json(p);assert(json && profiles_parse(q,json) && q->items[n].kind==7 && !strcmp(q->items[n].model,"auto"));free(json);
    {
        char first[96], second[96];
        strcpy(p->items[n].id,"custom-1");
        profile_session(&p->items[n],first);
        assert(!strcmp(first,"session-7-custom-1.txt"));
        strcpy(p->items[n].id,"abcdefghijkl");
        profile_session(&p->items[n],first);
        assert(!strcmp(first,"session-7-abcdefghijkl.txt") && strlen(first)==26);
        strcat(p->items[n].id,"m");
        profile_session(&p->items[n],first);assert(strncmp(first,"s7-",3)==0);
        strcpy(p->items[n].id,"test-exec-claude");
        p->items[n].kind=6; profile_session(&p->items[n],first);
        assert(!strcmp(first,"s6-cb6fb10ba6ff867e.txt"));
        assert(strlen(first)+4<=30); /* temporary and backup siblings stay distinct */
        p->items[n].kind=7; profile_session(&p->items[n],second);
        assert(strcmp(first,second));
        strcpy(p->items[n].id,"abcdefghijklmnopqrstuvwxyz12345");
        profile_session(&p->items[n],first);assert(strlen(first)+4<=30);
        p->items[n].id[30]='6';profile_session(&p->items[n],second);
        assert(strcmp(first,second));
        assert(save_text(first,"fixture-session",64));
        assert(save_text(first,"replacement-session",64));
        key=read_text(first,64);assert(key && !strcmp(key,"replacement-session"));free(key);
    }

    assert(profile_is_relay(5) && profile_is_relay(6) && profile_is_relay(7) && !profile_is_relay(8));
    free(p);
    free(q);
    puts("Profiles: independent keys, persistence, validation and launch options passed.");
    return 0;
}
