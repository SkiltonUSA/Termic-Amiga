/* Each tab opens a complete task. Reuse the main editor, CLI switch and
 * job lifecycle rather than creating four copies of the interface. */
#include "agent_tabs.h"
enum { AT_FIRST=6990,AT_CHILD=AT_FIRST+AGENT_TAB_COUNT,AT_PARENT,AT_DISMISS };
static struct AgentTabs agent_group;
static Object *agent_strip,*agent_tab_buttons[AGENT_TAB_COUNT];
static Object *agent_tab_control(int i)
{
    Object *o=TextObject,ButtonFrame,MUIA_Background,MUII_ButtonBack,
        MUIA_InputMode,MUIV_InputMode_RelVerify,MUIA_Text_SetMin,FALSE,
        MUIA_Text_Contents,"-",MUIA_CycleChain,1,End;
    if(o)notify(o,MUIA_Pressed,FALSE,AT_FIRST+i);
    return agent_tab_buttons[i]=o;
}
static Object *agent_tab_bar(void)
{
    Object *plus,*close;
    agent_strip=HGroup,MUIA_ShowMe,FALSE,MUIA_Group_Spacing,2,
        Child,agent_tab_control(0),Child,agent_tab_control(1),
        Child,agent_tab_control(2),Child,agent_tab_control(3),
        Child,plus=button("+",AT_CHILD),Child,close=button("x",AT_DISMISS),End;
    if(agent_strip){
        set(plus,MUIA_HorizWeight,0);set(close,MUIA_HorizWeight,0);
        set(plus,MUIA_ShortHelp,"Create an independent child agent from this saved task");
        set(close,MUIA_ShortHelp,"Dismiss related tabs. Tasks and jobs stay open.");
    }
    return agent_strip;
}
static void agent_tabs_render(const char *title)
{
    int i,k=agent_tab_find(&agent_group,current);
    if(!agent_strip)return;
    if(k<0 || agent_group.count<2){set(agent_strip,MUIA_ShowMe,FALSE);return;}
    if(title)agent_tab_link(&agent_group,current,title,k);
    for(i=0;i<AGENT_TAB_COUNT;i++) {
        struct AgentTab *tab=agent_group.items+i;
        if(i<agent_group.count){
            int j;char caption[136];
            for(j=0;j<16;j++)if(jobs[j].active && !strcmp(jobs[j].path,tab->path))break;
            snprintf(caption,sizeof(caption),"%s%s",j<16?"[Running] ":"",tab->title);
            SetAttrs(agent_tab_buttons[i],MUIA_Text_Contents,caption,MUIA_ShortHelp,tab->path,
                MUIA_Text_PreParse,i==k?"\33c\33b":"\33c",MUIA_Selected,i==k,TAG_DONE);
        }
        set(agent_tab_buttons[i],MUIA_ShowMe,i<agent_group.count);
    }
    set(agent_strip,MUIA_ShowMe,TRUE);
}
static void agent_tabs_reset(void)
{
    agent_group.count=0;
    if(agent_strip)set(agent_strip,MUIA_ShowMe,FALSE);
}
static void agent_tabs_pair(const char *other,const char *title)
{
    int k=agent_tab_find(&agent_group,current);
    if(k<0){
        agent_group.count=0;
        agent_tab_link(&agent_group,current,!strcmp(project,current)?"Main":FilePart(current),-1);
        k=0;
    }
    agent_tab_link(&agent_group,other,title,k);
}
