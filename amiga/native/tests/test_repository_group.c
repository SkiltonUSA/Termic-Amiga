#include <assert.h>
#include "../repository_group.h"

int main(void)
{
    struct RepoGroup g,restored;
    const char *lead="Work:Projects/client/Tasks/port";
    char *wire,name[48];int i;
    assert(rg_read(&g,lead,NULL));
    assert(!rg_add(&g,"Work:Projects/../other") && !rg_add(&g,lead));
    assert(rg_add(&g,"Work:Projects/server"));
    assert(rg_port(&g,0,"65535") && !rg_port(&g,1,"65535"));
    assert(!rg_port(&g,1,"65536") && !rg_port(&g,1,"-1") && !rg_port(&g,1,"0"));
    assert(!rg_port(&g,1,"9a") && rg_port(&g,1,"8000"));
    assert(rg_port(&g,0,"") && g.port[0]==0);
    assert(!rg_remove(&g,0) && !rg_remove(&g,2));
    strcpy(g.brief,"Link the clients.\nDon't send before review.");
    for(i=2;i<RG_MAX;i++){
        snprintf(name,sizeof(name),"Work:Projects/service-%d",i);
        assert(rg_add(&g,name));
    }
    assert(!rg_add(&g,"Work:Projects/full"));
    {
        char prompt[8193];
        assert(rg_instruction(&g,1,"Work:Projects",prompt,sizeof(prompt)));
        assert(strstr(prompt,"server (port 8000) [your task]") && !strstr(prompt,"Work:"));
        assert(strstr(prompt,g.brief) && strstr(prompt,"client/Tasks/port"));
        assert(!rg_instruction(&g,1,"Work:Projects",prompt,20));
        assert(!rg_instruction(&g,8,"Work:Projects",prompt,sizeof(prompt)));
    }
    wire=rg_write(&g);assert(wire);
    assert(rg_read(&restored,lead,wire));
    assert(!strcmp(restored.brief,g.brief) && restored.count==RG_MAX && restored.port[1]==8000);
    assert(rg_remove(&restored,1) && !strcmp(restored.member[1],g.member[2]) && !restored.port[1]);
    assert(!rg_read(&restored,"Work:Wrong",wire));free(wire);
    assert(!rg_read(&restored,lead,"{}"));
    assert(!rg_read(&restored,lead,"{\"version\":2,\"brief\":\"\",\"members\":[]}"));
    assert(!rg_read(&restored,lead,"{\"version\":1,\"brief\":\"\",\"members\":[{\"path\":\"Work:Projects/client/Tasks/port\",\"port\":0.5}]}"));
    return 0;
}
