#include "project_search.h"
enum { PS_OPEN=5600,PS_CLOSE,PS_START,PS_STOP,PS_GO };
static Object *search_window,*search_query,*search_results,*search_note,*search_view;
static struct ProjectSearch search_state;
static unsigned search_shown,search_reported_files;
static int search_stopped;
static int search_running(void) {return search_state.running;}
static void search_status(void)
{
    char note[180];
    snprintf(note,sizeof(note),"%s: %u matches, %u files; %u skipped%s.",
        search_state.running?"Searching":search_state.failed?"Read failed":search_stopped?"Stopped":"Complete",
        search_state.count,search_state.files,search_state.skipped,search_state.limited?"; limit reached":"");
    search_reported_files=search_state.files;
    set(search_note,MUIA_Text_Contents,note);
}
static void search_tick(void)
{
    int i;unsigned old=search_state.count;
    if(!search_state.running)return;
    /* A small batch bounds each UI turn, even in trees full of excluded files. */
    for(i=0;i<4 && search_state.running;i++)project_search_step(&search_state);
    if(old!=search_state.count)set(search_results,MUIA_List_Quiet,TRUE);
    while(search_shown<search_state.count) {
        char row[320];struct SearchHit *h=search_state.hits+search_shown++;
        snprintf(row,sizeof(row),"%s:%u  %s",h->path,h->line,h->excerpt);
        DoMethod(search_results,MUIM_List_InsertSingle,row,MUIV_List_Insert_Bottom);
    }
    if(old!=search_state.count){
        if(!old)set(search_results,MUIA_List_Active,0);
        set(search_results,MUIA_List_Quiet,FALSE);
    }
    if(old!=search_state.count || !search_state.running || search_state.files-search_reported_files>=8)
        search_status();
}
static int search_build_window(void)
{
    search_window=ResponsiveWindowObject,MUIA_Window_Title,"Termic: Find in workspace",
        MUIA_Window_ID,MAKE_ID('T','F','N','D'),MUIA_Window_Width,720,MUIA_Window_Height,380,
        WindowContents,VGroup,Child,label("Search source and guidance in the current workspace"),
        Child,HGroup,Child,search_query=entry(80),Child,button("Find",PS_START),End,
        Child,search_note=label("Case-insensitive text; one result per matching line."),
        Child,search_view=list(&search_results),Child,HGroup,Child,button("Open",PS_GO),
        Child,button("Stop",PS_STOP),Child,HVSpace,Child,button("Close",PS_CLOSE),End,End,End;
    if(!search_window)return 0;
    DoMethod(app,OM_ADDMEMBER,search_window);
    notify(search_window,MUIA_Window_CloseRequest,TRUE,PS_CLOSE);
    notify(search_query,MUIA_String_Acknowledge,MUIV_EveryTime,PS_START);
    notify(search_view,MUIA_Listview_DoubleClick,TRUE,PS_GO);return 1;
}
static void search_event(ULONG id)
{
    int n;struct SearchHit *h;
    switch(id) {
    case PS_OPEN:set(search_window,MUIA_Window_Open,TRUE);set(search_window,MUIA_Window_ActiveObject,search_query);break;
    case PS_CLOSE:project_search_close(&search_state);set(search_window,MUIA_Window_Open,FALSE);break;
    case PS_STOP:
        if(search_state.running){search_stopped=1;project_search_close(&search_state);search_status();}
        break;
    case PS_START:
        if(!save_current())break;
        DoMethod(search_results,MUIM_List_Clear);search_shown=0;search_stopped=0;
        if(!project_search_start(&search_state,current,(char *)value(search_query,MUIA_String_Contents),0))
            set(search_note,MUIA_Text_Contents,"Enter search text and select a readable workspace.");
        else {search_status();arm_timer();}
        break;
    case PS_GO:
        n=value(search_results,MUIA_List_Active);if(n<0 || n>=(int)search_state.count)break;
        if(strcmp(current,search_state.root)) {
            set(search_note,MUIA_Text_Contents,"Workspace changed. Run Find again before opening a result.");break;
        }
        h=search_state.hits+n;if(!open_file(h->path))break;
        workspace_select(1);
        SetAttrs(source,MUIA_TextEditor_CursorY,h->line-1,MUIA_TextEditor_CursorX,h->column,TAG_DONE);
        set(win,MUIA_Window_Activate,TRUE);set(win,MUIA_Window_ActiveObject,source);break;
    }
}
