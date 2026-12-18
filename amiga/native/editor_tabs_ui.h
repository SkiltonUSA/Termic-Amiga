/* One native editor, several file positions. Only switch after a successful save. */
#include "editor_tabs.h"
enum { TAB_FIRST=6850,TAB_CLOSE=TAB_FIRST+TAB_COUNT,ED_COMPLETE };
static Object *tab_bar,*tab_button[TAB_COUNT];
static struct EditorPlace editor_places[EDITOR_PLACES],*tabs;
static unsigned next_place;
static Object *tab_control(int i)
{
    Object *o=TextObject,ButtonFrame,MUIA_Background,MUII_ButtonBack,
        MUIA_InputMode,MUIV_InputMode_RelVerify,MUIA_Text_PreParse,"\33c",
        MUIA_Text_SetMin,FALSE,MUIA_Text_Contents,"-",MUIA_CycleChain,1,End;
    if(o)notify(o,MUIA_Pressed,FALSE,TAB_FIRST+i);
    return tab_button[i]=o;
}
static Object *tab_close_control(void)
{
    Object *close=TextObject,ButtonFrame,MUIA_Background,MUII_ButtonBack,
        MUIA_InputMode,MUIV_InputMode_RelVerify,MUIA_Text_PreParse,"\33c",
        MUIA_FixWidthTxt,"  x  ",MUIA_Text_Contents,"x",MUIA_CycleChain,1,
        MUIA_ShortHelp,"Close active file tab (Right Amiga W)",End;
    if(close)notify(close,MUIA_Pressed,FALSE,TAB_CLOSE);
    return close;
}
static Object *file_tabs(void)
{
    return tab_bar=HGroup,MUIA_ShowMe,FALSE,MUIA_Group_Spacing,2,
      Child,tab_control(0),Child,tab_control(1),Child,tab_control(2),Child,tab_control(3),
      Child,tab_close_control(),End;
}
static void render_tabs(void)
{
    int i;
    for(i=0;i<TAB_COUNT;i++){
        if(i<tabs->count) {
            char *file=tabs->tabs[i].file;
            SetAttrs(tab_button[i],MUIA_Text_Contents,FilePart(file),MUIA_ShortHelp,file,
                     MUIA_Text_PreParse,i==tabs->active?"\33c\33b":"\33c",
                     MUIA_Selected,i==tabs->active,TAG_DONE);
        }
        set(tab_button[i],MUIA_ShowMe,i<tabs->count);
    }
    set(tab_bar,MUIA_ShowMe,tabs->count>1);
}
static void remember_editor(void)
{
    struct FileTab *t;
    if(!tabs || !*opened || !source_loaded || strcmp(current,tabs->task))return;
    t=tab_visit(tabs,opened);
    t->x=value(source,MUIA_TextEditor_CursorX);
    t->y=value(source,MUIA_TextEditor_CursorY);
}
static void tabs_for_task(void)
{
    int i;
    for(i=0;i<EDITOR_PLACES;i++)
        if(!strcmp(editor_places[i].task,current)){tabs=editor_places+i;return;}
    tabs=&editor_places[next_place];
    next_place=(next_place+1)%EDITOR_PLACES;
    memset(tabs,0,sizeof(*tabs));strcpy(tabs->task,current);
}
static void load_tab(const char *file,int running)
{
    struct FileTab *t;
    if(!tabs || strcmp(tabs->task,current))tabs_for_task();
    load_source(file,running);
    t=tab_visit(tabs,opened);
    if(source_loaded && (t->x || t->y))
        SetAttrs(source,MUIA_TextEditor_CursorY,t->y,MUIA_TextEditor_CursorX,t->x,TAG_DONE);
    render_tabs();
}
static int open_file(const char *name)
{
    if(source_loaded && workspace_name_equal(opened,name)){select_open_file();return 1;}
    if(!save_current()){select_open_file();return 0;}
    remember_editor();load_tab(name,busy(current));return source_loaded;
}
static void restore_editor(int running)
{
    char path[PATH_SIZE];int i,k;
    tabs_for_task();
    for(k=tabs->count-1;k>=0;k--){
        for(i=0;i<file_count;i++)if(workspace_name_equal(tabs->tabs[k].file,file_names[i]))break;
        if(i==file_count)tab_remove(tabs,k);
    }
    if(tabs->count){
        join(path,current,tabs->tabs[tabs->active].file);
        if(exists(path)){load_tab(tabs->tabs[tabs->active].file,running);return;}
        tab_remove(tabs,tabs->active);refresh_files();
    }
    load_tab("main.c",running);
}
static void tab_event(int id)
{
    char path[PATH_SIZE];int k=id-TAB_FIRST;
    if(!tabs || tabs->count<2)return;
    if(id==TAB_CLOSE){
        if(!save_current())return;
        tab_remove(tabs,tabs->active);k=tabs->active;
    } else {
        if(k<0 || k>=tabs->count || k==tabs->active){render_tabs();return;}
        if(!save_current()){render_tabs();return;}
        remember_editor();
    }
    join(path,current,tabs->tabs[k].file);
    if(!exists(path)){
        tab_remove(tabs,k);refresh_files();
        if(id==TAB_CLOSE)restore_editor(busy(current));else render_tabs();
        message("File no longer exists. Refreshed the file list.");return;
    }
    load_tab(tabs->tabs[k].file,busy(current));
    set(win,MUIA_Window_ActiveObject,source);
}
