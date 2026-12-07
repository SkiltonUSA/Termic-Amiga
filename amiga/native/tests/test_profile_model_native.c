/* Native file/errno and per-task model selection, without credentials or AI calls. */
#include "../profiles.h"
#include "../native.h"
#include "../workspace.h"
#include <proto/dos.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(int argc,char **argv)
{
 struct AgentProfiles *p;BPTR lock,previous;int failed=0,n;char path[512];
 if(argc!=2 || !strstr(argv[1],"/Acceptance/") || strlen(argv[1])>380)return 20;
 lock=Lock(argv[1],ACCESS_READ);if(!lock)return 20;previous=CurrentDir(lock);
 p=calloc(1,sizeof(*p));if(!p){CurrentDir(previous);UnLock(lock);return 20;}
#define CHECK(x) do {if(!(x)){failed=__LINE__;goto done;}}while(0)
 profiles_defaults(p);CHECK(profile_selected(p)==2);
 CHECK(save_text("agent-profile","openai",31));
 CHECK(save_text(".agent-model.json","{\"profile\":\"openai\",\"model\":\"fixture-model\"}",512));
 CHECK(profile_selected(p)==0 && !strcmp(p->items[0].model,"fixture-model"));
 CHECK(save_text("agent-profile","tiny",31));CHECK(profile_selected(p)==2 && !strcmp(p->items[2].model,"tiny-2.1"));
 CHECK(save_text(".agent-model.json","broken",512));CHECK(profile_selected(p)<0);
 CHECK(save_text(".agent-model.json","{\"profile\":\"tiny\",\"model\":\"other\"}",512));CHECK(profile_selected(p)<0);
 CHECK(DeleteFile(".agent-model.json"));CHECK(profile_selected(p)==2);
 n=profile_add(p,5,-1);CHECK(n>=0);
 CHECK(save_text("agent-profile",p->items[n].id,31));
 snprintf(path,sizeof(path),"{\"profile\":\"%s\",\"model\":\"fixture-codex\"}",p->items[n].id);
 CHECK(save_text(".agent-model.json",path,512));CHECK(profile_selected(p)==n && !strcmp(p->items[n].model,"fixture-codex"));
done:
 snprintf(path,sizeof(path),"%s line=%d",failed?"FAIL":"PASS",failed);
 save_text("profile.result",path,80);puts(path);free(p);CurrentDir(previous);UnLock(lock);return failed?20:0;
}
