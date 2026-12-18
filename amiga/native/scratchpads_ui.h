#include "note_preview.h"
enum {SP_CLOSE=5401,SP_SELECT,SP_NEW,SP_SAVE,SP_SCOPE,SP_REFRESH,SP_PREVIEW};
static Object *pad_window,*pad_list,*pad_name,*pad_note;
static Object *pad_scope,*pad_pages,*pad_toggle;
static const char *pad_scopes[]={"Task","Workspace","All Workspaces",NULL};
static char pad_roots[3][PATH_SIZE],*pad_original;
static int pad_scope_index;
static char pad_root[PATH_SIZE],pad_names[MAX_ITEMS][80];
static int pad_count,pad_selected=-1,pad_loading;
static int pad_id(const char *s)
{
    unsigned n=0;if(!s || !*s)return 0;
    for(;*s;s++)if(++n>=80 || (!isalnum((unsigned char)*s) && *s!='-' && *s!='_'))return 0;
    return 1;
}
static int pad_save(void)
{
    char path[PATH_SIZE],dir[PATH_SIZE],*text;int ok;
    if(pad_selected<0 || pad_selected>=pad_count || !value(pad_text,MUIA_TextEditor_HasChanged))return 1;
    if(busy(pad_root)){set(pad_note,MUIA_Text_Contents,"Task is queued or running. Notes will remain open until you can save.");return 0;}
    join(dir,pad_root,".scratchpads");join(path,dir,pad_names[pad_selected]);
    {
        char *disk=read_text(path,SOURCE_LIMIT);
        int conflict=!disk || !pad_original || strcmp(disk,pad_original);
        free(disk);
        if(conflict){
            set(pad_note,MUIA_Text_Contents,"Note changed elsewhere. Copy your edits before reloading.");
            return 0;
        }
    }
    text=(char *)DoMethod(pad_text,MUIM_TextEditor_ExportText);if(!text)return 0;
    ok=save_text(path,text,SOURCE_LIMIT);
    if(ok){free(pad_original);pad_original=malloc(strlen(text)+1);if(pad_original)strcpy(pad_original,text);}
    FreeVec(text);
    if(ok)set(pad_text,MUIA_TextEditor_HasChanged,FALSE);
    set(pad_note,MUIA_Text_Contents,ok?"Note saved. Previous contents retained in .bak.":"Note could not be saved (32 KiB limit). Keep this window open.");return ok;
}
/* Keep the editable object alive. Preview must not disturb Undo or save a styled copy. */
static void pad_view(int preview)
{
    char *text,*rendered;
    if(preview){
        text=(char *)DoMethod(pad_text,MUIM_TextEditor_ExportText);
        rendered=text?note_preview(text):NULL;
        if(text)FreeVec(text);
        if(!rendered){
            set(pad_note,MUIA_Text_Contents,"Cannot preview this note. Check free memory and the 32 KiB limit.");
            return;
        }
        set(pad_preview,MUIA_TextEditor_Contents,rendered);free(rendered);
        set(pad_preview,MUIA_TextEditor_Prop_First,0);
    }
    set(pad_pages,MUIA_Group_ActivePage,preview);
    set(pad_toggle,MUIA_Text_Contents,preview?"Edit":"Preview");
    if(!preview)set(pad_preview,MUIA_TextEditor_Contents,"");
}
static void pad_refresh(void)
{
    BPTR lock;struct FileInfoBlock *fib;char dir[PATH_SIZE];
    pad_view(0);set(pad_toggle,MUIA_Disabled,TRUE);
    free(pad_original);pad_original=NULL;
    pad_loading=1;pad_count=0;pad_selected=-1;join(dir,pad_root,".scratchpads");
    set(pad_list,MUIA_List_Quiet,TRUE);DoMethod(pad_list,MUIM_List_Clear);lock=Lock((STRPTR)dir,ACCESS_READ);fib=AllocDosObject(DOS_FIB,NULL);
    if(lock && fib && Examine(lock,fib))while(ExNext(lock,fib) && pad_count<MAX_ITEMS)
        if(fib->fib_DirEntryType==ST_FILE && pad_id(fib->fib_FileName)) {
            strcpy(pad_names[pad_count++],fib->fib_FileName);
            DoMethod(pad_list,MUIM_List_InsertSingle,fib->fib_FileName,MUIV_List_Insert_Bottom);
        }
    if(fib)FreeDosObject(DOS_FIB,fib);if(lock)UnLock(lock);
    set(pad_text,MUIA_TextEditor_Contents,"");set(pad_text,MUIA_TextEditor_HasChanged,FALSE);
    editor_readonly(pad_text,TRUE);set(pad_list,MUIA_List_Active,MUIV_List_Active_Off);set(pad_list,MUIA_List_Quiet,FALSE);pad_loading=0;
    set(pad_note,MUIA_Text_Contents,pad_root);
}
static int pad_build_window(void)
{
    pad_window=ResponsiveWindowObject,MUIA_Window_Title,"Termic: Scratchpads",
        MUIA_Window_ID,MAKE_ID('T','P','A','D'),MUIA_Window_Width,800,MUIA_Window_Height,460,
        WindowContents,VGroup,Child,HGroup,Child,pad_scope=cycle(pad_scopes),Child,pad_note=elastic_label("Notes"),End,
        Child,HGroup,Child,VGroup,MUIA_Weight,25,Child,list(&pad_list),Child,pad_name=entry(80),
        Child,button("New note",SP_NEW),End,Child,pad_pages=VGroup,MUIA_Weight,75,MUIA_Group_PageMode,TRUE,
        Child,editor(&pad_text,0),Child,editor(&pad_preview,1),End,End,
        Child,HGroup,Child,button("Save",SP_SAVE),Child,pad_toggle=button("Preview",SP_PREVIEW),
        Child,button("Refresh",SP_REFRESH),Child,HVSpace,
        Child,button("Close",SP_CLOSE),End,End,End;
    if(!pad_window)return 0;DoMethod(app,OM_ADDMEMBER,pad_window);
    set(pad_toggle,MUIA_ShortHelp,"Preview headings, tasks, quotations and code without saving. Edit returns to the original text.");
    notify(pad_window,MUIA_Window_CloseRequest,TRUE,SP_CLOSE);
    notify(pad_scope,MUIA_Cycle_Active,MUIV_EveryTime,SP_SCOPE);
    notify(pad_list,MUIA_List_Active,MUIV_EveryTime,SP_SELECT);
    notify(pad_name,MUIA_String_Acknowledge,MUIV_EveryTime,SP_NEW);return 1;
}
static void pad_event(ULONG id)
{
    char path[PATH_SIZE],dir[PATH_SIZE],*text;const char *name;int n;
    switch(id) {
    case SP_OPEN:
        if(!pad_save())break;
        strcpy(pad_roots[0],current);strcpy(pad_roots[1],project);strcpy(pad_roots[2],project_root);
        pad_scope_index=0;SetAttrs(pad_scope,MUIA_NoNotify,TRUE,MUIA_Cycle_Active,0,TAG_DONE);
        strcpy(pad_root,current);pad_refresh();set(pad_window,MUIA_Window_Open,TRUE);break;
    case SP_SCOPE:
        n=value(pad_scope,MUIA_Cycle_Active);if(n==pad_scope_index)break;
        if(n<0 || n>2 || !pad_save()){
            SetAttrs(pad_scope,MUIA_NoNotify,TRUE,MUIA_Cycle_Active,pad_scope_index,TAG_DONE);break;
        }
        pad_scope_index=n;strcpy(pad_root,pad_roots[n]);pad_refresh();break;
    case SP_CLOSE:if(pad_save())set(pad_window,MUIA_Window_Open,FALSE);break;
    case SP_PREVIEW:
        if(pad_selected<0)break;
        pad_view(!value(pad_pages,MUIA_Group_ActivePage));
        set(pad_window,MUIA_Window_ActiveObject,value(pad_pages,MUIA_Group_ActivePage)?pad_preview:pad_text);
        break;
    case SP_SAVE:pad_save();break;
    case SP_REFRESH:
        if(value(pad_text,MUIA_TextEditor_HasChanged) &&
           !__termic_mui_request(MUIMasterBase,app,pad_window,0,"Reload notes","_Reload|_Cancel",
           "Discard your unsaved note edits and reload from disk?",NULL))break;
        pad_refresh();break;
    case SP_SELECT:
        if(pad_loading)break;n=value(pad_list,MUIA_List_Active);
        if(n<0 || n>=pad_count || n==pad_selected)break;
        if(!pad_save()) {SetAttrs(pad_list,MUIA_NoNotify,TRUE,MUIA_List_Active,pad_selected,TAG_DONE);break;}
        join(dir,pad_root,".scratchpads");join(path,dir,pad_names[n]);text=read_text(path,SOURCE_LIMIT);
        if(!text) {SetAttrs(pad_list,MUIA_NoNotify,TRUE,MUIA_List_Active,pad_selected,TAG_DONE);set(pad_note,MUIA_Text_Contents,"Cannot read note (binary, missing or larger than 32 KiB).");break;}
        pad_view(0);set(pad_toggle,MUIA_Disabled,FALSE);
        pad_selected=n;free(pad_original);pad_original=text;set(pad_text,MUIA_TextEditor_Contents,text);
        set(pad_text,MUIA_TextEditor_HasChanged,FALSE);editor_readonly(pad_text,busy(pad_root));break;
    case SP_NEW:
        name=(char *)value(pad_name,MUIA_String_Contents);
        if(!pad_id(name) || busy(pad_root) || !pad_save()) {
            set(pad_note,MUIA_Text_Contents,"Use a new note name containing letters, numbers, - or _. Task must be idle.");break;
        }
        join(dir,pad_root,".scratchpads");join(path,dir,name);
        if(exists(path) || !mkdir_safe(dir) || !save_text(path,"",SOURCE_LIMIT)) {
            set(pad_note,MUIA_Text_Contents,"Note already exists, or its drawer cannot be written.");break;
        }
        {char selected[80];strcpy(selected,name);pad_refresh();
         for(n=0;n<pad_count;n++)if(!strcmp(pad_names[n],selected))set(pad_list,MUIA_List_Active,n);}
        set(pad_name,MUIA_String_Contents,"");break;
    }
}
/* The existing MCP signal is the wakeup. Don't poll files on idle ticks. */
static void pad_external_change(void)
{
    char path[PATH_SIZE],dir[PATH_SIZE],*text;
    if(!value(pad_window,MUIA_Window_Open) || pad_scope_index || pad_selected<0)return;
    join(dir,pad_root,".scratchpads");join(path,dir,pad_names[pad_selected]);
    text=read_text(path,SOURCE_LIMIT);
    if(text && pad_original && !strcmp(text,pad_original)){free(text);return;}
    if(!text || value(pad_text,MUIA_TextEditor_HasChanged)){
        set(pad_note,MUIA_Text_Contents,"Note changed elsewhere. Copy your edits before reloading.");free(text);return;
    }
    free(pad_original);pad_original=text;
    set(pad_text,MUIA_TextEditor_Contents,text);set(pad_text,MUIA_TextEditor_HasChanged,FALSE);
    set(pad_note,MUIA_Text_Contents,"Updated from disk.");
    if(value(pad_pages,MUIA_Group_ActivePage)){pad_view(0);pad_view(1);}
}
