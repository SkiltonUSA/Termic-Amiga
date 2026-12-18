/* Studio313, Dominic Skilton | 17 December 2026 | AGPL-3.0-or-later
 * A left-click route to the main window's native menus.
 * Read titles and enabled states on demand, never from the idle loop. */
#ifndef MUIM_Menustrip_Popup
/* The older SDK omits this MUI 5 method. */
#define MUIM_Menustrip_Popup 0x80420e76UL
#endif
enum { BAR_FIRST=8100, BAR_COUNT=7 };
static Object *bar_titles[BAR_COUNT],*bar_buttons[BAR_COUNT];

static APTR bar_children(Object *group)
{
    struct MinList *list=(struct MinList *)value(group,MUIA_Family_List);
    return list?list->mlh_Head:NULL;
}
static Object *bar_action(int symbol,const char *help,int action)
{
    Object *o=action_icon(symbol,help);
    if(o)notify(o,MUIA_Pressed,FALSE,action);
    return o;
}
static Object *bar_build(Object *strip)
{
    APTR cursor=bar_children(strip);
    Object *row=HGroup,MUIA_Group_Spacing,0,End;
    int i;
    if(!row)return NULL;
    for(i=0;i<BAR_COUNT;i++){
        const char *title;
        bar_titles[i]=NextObject(&cursor);
        if(!bar_titles[i])goto fail;
        title=(char *)value(bar_titles[i],MUIA_Menu_Title);
        bar_buttons[i]=TextObject,MUIA_Text_Contents,title,MUIA_Text_PreParse,"\33c",
            MUIA_Font,bodyfont?(ULONG)bodyfont:MUIV_Font_Normal,
            MUIA_Background,MUII_ButtonBack,MUIA_InputMode,MUIV_InputMode_RelVerify,
            MUIA_Text_SetMax,TRUE,MUIA_InnerLeft,4,MUIA_InnerRight,4,
            MUIA_InnerTop,3,MUIA_InnerBottom,3,End;
        if(!bar_buttons[i])goto fail;
        DoMethod(row,OM_ADDMEMBER,bar_buttons[i]);
        notify(bar_buttons[i],MUIA_Pressed,FALSE,BAR_FIRST+i);
    }
    if(NextObject(&cursor))goto fail;
    DoMethod(row,OM_ADDMEMBER,HVSpace);
    return row;
fail:
    MUI_DisposeObject(row);return NULL;
}
static Object *bar_popup(int index)
{
    APTR cursor=bar_children(bar_titles[index]);
    Object *item,*copy,*menu,*popup=MenustripObject,End;
    if(!popup)return NULL;
    menu=new_menu(popup,(char *)value(bar_titles[index],MUIA_Menu_Title));
    while((item=NextObject(&cursor))){
        ULONG id=value(item,MUIA_UserData);
        copy=MenuitemObject,MUIA_Menuitem_Title,id?value(item,MUIA_Menuitem_Title):(ULONG)NM_BARLABEL,
            MUIA_Menuitem_Enabled,id && value(item,MUIA_Menuitem_Enabled),
            MUIA_Menuitem_Shortcut,value(item,MUIA_Menuitem_Shortcut),MUIA_UserData,id,End;
        if(!copy){MUI_DisposeObject(popup);return NULL;}
        DoMethod(menu,OM_ADDMEMBER,copy);
    }
    return popup;
}
static int bar_event(ULONG event)
{
    int index;ULONG chosen;
    Object *popup,*button;
    if(event<BAR_FIRST || event>=BAR_FIRST+BAR_COUNT)return 0;
    index=event-BAR_FIRST;button=bar_buttons[index];
    update_menus();
    popup=bar_popup(index);
    if(!popup){message("Cannot open menu. Use the right mouse button.");return 1;}
    set(button,MUIA_Selected,TRUE);
    chosen=DoMethod(popup,MUIM_Menustrip_Popup,button,0,0,_mheight(button));
    set(button,MUIA_Selected,FALSE);
    MUI_DisposeObject(popup);
    if(chosen && chosen!=(ULONG)-1)DoMethod(app,MUIM_Application_ReturnID,chosen);
    return 1;
}
