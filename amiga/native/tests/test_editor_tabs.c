#include "../editor_tabs.h"
#include <assert.h>
#include "../agent_tabs.h"
static void groups(void)
{
    struct AgentTabs group={0};
    char paths[3][384]={"Work:Alpha","Work:Alpha/Tasks/first","Work:Alpha/Tasks/second"};
    assert(agent_parent_index(agent_parent_key(paths[0],paths[0]),paths,3)==0);
    assert(agent_parent_index(agent_parent_key(paths[0],paths[2]),paths,3)==2);
    assert(!agent_parent_key(paths[0],"Work:Alpha2/Tasks/first"));
    assert(!agent_parent_key(paths[0],"Work:Al"));
    assert(agent_parent_index("Tasks/../config",paths,3)<0);
    assert(agent_parent_index("Tasks/work:other",paths,3)<0);
    assert(agent_parent_index("Tasks/missing",paths,3)<0);
    agent_tab_link(&group,paths[0],"Main",-1);
    agent_tab_link(&group,paths[1],"Inspect",0);
    agent_tab_link(&group,paths[2],"Test",1);
    agent_tab_link(&group,paths[1],"Review",2);
    assert(group.count==3 && !strcmp(group.items[1].title,"Review"));
    agent_tab_link(&group,"Third","Third",0);
    agent_tab_link(&group,"Fourth","Fourth",0);
    assert(group.count==4 && agent_tab_find(&group,paths[0])==0);
    assert(agent_tab_find(&group,paths[1])==-1 && agent_tab_find(&group,"Fourth")==3);
    agent_tab_link(&group,"Fifth","Fifth",3);
    assert(group.count==4 && agent_tab_find(&group,"Fourth")==2);
}
int main(void)
{
    struct EditorPlace p={0};
    int i;char tail[80];groups();
    assert(identifier_at("int a;\n  render_3();",4,1,tail) && !strcmp(tail,"render_3"));
    assert(identifier_at("render(",6,0,tail) && !strcmp(tail,"render"));
    assert(identifier_at("render(",0,0,tail) && !strcmp(tail,"render"));
    assert(!identifier_at("abc\n  ",0,1,tail));
    assert(!identifier_at("123abc",4,0,tail));
    assert(!identifier_at("foo",4,0,tail));
    assert(identifier_tail("int long_name;\n  lon",5,1,tail) && !strcmp(tail,"g_name"));
    assert(identifier_tail("read_byte read_word re",22,0,tail) && !strcmp(tail,"ad_"));
    assert(!identifier_tail("read_byte red re",16,0,tail));
    assert(!identifier_tail("int ident; idd",13,0,tail));
    assert(!identifier_tail("long_name lo",1234,0,tail));
    assert(!identifier_tail("long_name lo",0,50,tail));
    tab_visit(&p,"main.c")->x=19;
    tab_visit(&p,"one.c")->y=17;
    tab_visit(&p,"two.py");
    tab_visit(&p,"three.h");
    assert(tab_visit(&p,"MAIN.c")->x==19 && p.count==4);
    tab_visit(&p,"four.rs");
    assert(tab_find(&p,"one.c")==-1 && tab_find(&p,"main.c")==0);
    tab_remove(&p,0);
    assert(!strcmp(p.tabs[p.active].file,"four.rs"));
    for(i=0;i<3;i++)tab_remove(&p,p.active);
    assert(p.count==0 && p.active==0);
    assert(tab_visit(&p,"one.c")->y==0);
    assert(quick_score("src/helper.c","HLPC")>0);
    assert(quick_score("src/helper.c","lh")==0);
    assert(quick_score("src/main.c","main")>quick_score("m_a_i_n.c","main"));
    assert(quick_score("ab","")==1);
    return 0;
}
