/* Termic Amiga - MUI workspace
 * Amiga adaptation: Studio313, Dominic Skilton
 * Documentation date: 2026-12-07
 * - Build the native workspace, editor and task views.
 * - Dispatch UI events while worker processes handle long operations.
 * Licence: GNU AGPL v3 or later (AGPL-3.0-or-later); see LICENSE.
 * Original Termic and dependency credits remain in README.md and their notices.
 */
/* Integrated AmigaOS workspace. All MUI calls stay on the UI task; long
 * operations run in TermicAgent processes with per-workspace locking. */
#include "mui_compat.h"
#include "native.h"
#include "conversation.h"
#include "profiles.h"
#include "syntax.h"
#include "version.h"
#include "workspace.h"
#include "taskflow.h"
#include "job_watch.h"
#include "change_review.h"
#include "diagnostics.h"
#include "activity_monitor.h"
#include <ctype.h>
#include <devices/timer.h>
#include <dos/dosextens.h>
#include <dos/dostags.h>
#include <exec/memory.h>
#include <libraries/asl.h>
#include <libraries/gadtools.h>
#include <mui/TextEditor_mcc.h>
#include <proto/asl.h>
#include <proto/diskfont.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/graphics.h>
#include <proto/icon.h>
#include <proto/intuition.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <workbench/workbench.h>
#include "install_layout.h"
#include "gui_break.h"
#include "gui_control.h"
#include "relay_capacity.h"
#include "view_cache.h"
#include "catalog_cache.h"

struct Library *MUIMasterBase, *IconBase, *DiskfontBase, *AslBase;
struct GfxBase *GfxBase;
static struct TextFont *bodyfont, *codefont;
struct IntuitionBase *IntuitionBase;
static ULONG termic_key_event(struct IntuiMessage *im);
#include "mui_viewport.h"
const char version_tag[] = TERMIC_VERSION_TAG("TermicNative");
const char stack_size[] = "$STACK:262144";
#define MAX_ITEMS 128
#define PATH_SIZE 384
static Object *app, *win, *navigation, *navigation_view, *files, *file_view, *pages, *source, *prompt, *output, *review,
    *transcript, *cli_output, *cli_directory, *cli_execute, *editor_save, *compact_save, *guide_text, *pad_text, *pad_preview, *pv_text, *rg_description;
static Object *profile_instructions_editor,*workspace_form_description;
static Object *prompts_body,*diagnostic_list,*diagnostic_view;
static struct Diagnostic diagnostic_rows[DIAGNOSTIC_MAX];
static struct DiagnosticCursor diagnostic_cursor;
static int diagnostic_count;
static Object *status, *heading, *filename, *newname, *model, *keyfield,
    *command, *command_mode, *commit, *findtext, *buildcommand, *projectdrawer;
static char project_paths[MAX_ITEMS][PATH_SIZE], task_paths[MAX_ITEMS+1][PATH_SIZE],
    file_names[MAX_ITEMS][184];
static char current[PATH_SIZE], opened[184], project[PATH_SIZE];
static char workspace_title[121];
static char project_root[PATH_SIZE] = "Termic:Projects";
static const char *starter_project = "Termic:Project";
static const char *template_project = "Termic:Template";
static int project_count, task_count, file_count, loading, source_loaded = 1, prompt_loaded = 1;
static ULONG cli_key_event(struct IntuiMessage *im);
static const char *command_modes[] = {"CLI", "ARexx", "MicroPython", "Pi Python 3", "Pi Linux", NULL};

enum
{
    QUIT = 1,
    NAV_SELECT,
    NAV_TOGGLE,
    FILESEL,
    NEWPROJECT,
    NEWTASK,
    SAVE,
    BUILD,
    RUN,
    AGENT,
    CANCEL,
    NEWFILE,
    REFRESH,
    PROBE,
    SETTINGS,
    SAVECONFIG,
    SHELL,
    DIFF,
    GITSTATUS,
    GITINIT,
    GITCOMMIT,
    UNDO,
    REDO,
    CUT,
    COPY,
    PASTE,
    SAVETASK,
    RENAMEPROJECT,
    RENAMETASK,
    MARKDONE,
    PAGE_AGENT,
    PAGE_EDITOR,
    PAGE_OUTPUT,
    PAGE_CHANGES,
    PAGE_SETTINGS,
    FIND,
    FINDNEXT,
    SAVEBUILD,
    NEWSESSION,
    IMPORTPROJECT,
    FOCUSFILE,
    FOCUSEDITOR,
    FOCUSCOMMIT,
    FOCUSCOMMAND,
    ABOUT,
    ABOUTCLOSE,
    HELP,
    USECONFIG,
    CANCELCONFIG,
    MUIPREFS,
    UPDATE_MENUS,
    SELECTALL,
    ERASE,
    WINDOW_DEPTH,
    WINDOW_ZOOM,
    SHORTCUTS, SHORTCUTSCLOSE, INSTRUCTIONS, HISTORY, HISTORYFIND, HISTORYNEXT,
    LASTPROMPT, MENTION, COMMANDS, COMMANDSCLOSE, CLI_INLINE, CLI_FIELD, CLI_RESET, CLI_STOP_UI, CLI_MODE, NAV_FILTER, NAV_HIDE_PROJECT, NAV_HIDE_TASK, NAV_ARCHIVE_PROJECT, NAV_ARCHIVE_TASK, NAV_DELETE_PROJECT, NAV_DELETE_TASK, NAV_DELETE_CONFIRM, NAV_DELETE_CANCEL, WF_OPEN, WF_EDIT, WF_ROW_ADD, WF_MODE, WF_PROFILE, WF_REPO, WF_SAVE, WF_CLOSE, APP_ICONIFY=5199, CR_OPEN=5200, SP_OPEN=5400, GT_OPEN=5500
};
struct Job
{
    char path[PATH_SIZE];
    int active, polls, host;
} jobs[16];
#include "activity_scroll.h"

static struct ActivityView activity;
static struct ViewStore view_store;
static struct LogView agent_view,log_view;
static unsigned long shown_log_revision;
static unsigned long activity_agent_revision,activity_log_revision;
static char *shown_output;
static size_t shown_size,shown_capacity;
static int view_cache_registered;
static void view_cache_cleanup(void)
{
    log_view_close(&agent_view);log_view_close(&log_view);view_store_close(&view_store);
    free(shown_output);shown_output=NULL;shown_size=shown_capacity=0;
}
static int monitor_fixture;
static int transcript_pending;
static void editor_recolour(void);
static int colour_pending,colour_delay;
static int task_uses_relay(const char *path);
static void broadcast_open(void);
static int broadcast_event(ULONG id);
static void flow_tick(void), flow_changed(void), flow_completed(const char *, int);
static struct MsgPort *timer_port;
static struct timerequest *timer_io;
static int timer_open, timer_pending, control_registered;
static ULONG timer_slice, job_timer_elapsed;
static struct MsgPort control_port;
static ULONG value(Object *o, ULONG a)
{
    ULONG v = 0;
    get(o, a, &v);
    return v;
}
static void notify(Object *o, ULONG a, ULONG v, ULONG id)
{
    DoMethod(o, MUIM_Notify, a, v, app, 2, MUIM_Application_ReturnID, id);
}
static Object *label(const char *s)
{
    return TextObject, MUIA_Font, bodyfont ? (ULONG)bodyfont : MUIV_Font_Normal, MUIA_Text_Contents,
           s, End;
}
static Object *elastic_label(const char *s)
{
    return TextObject,MUIA_Font,bodyfont?(ULONG)bodyfont:MUIV_Font_Normal,
        MUIA_Text_Contents,s,MUIA_Text_SetMin,FALSE,MUIA_ShortHelp,s,End;
}
#include "action_icons.h"
static Object *button(const char *s, int id)
{
    int kind=(id==WF_SAVE || id==WF_CLOSE || id==NAV_DELETE_CONFIRM || id==NAV_DELETE_CANCEL || id==SAVEBUILD || id==SAVECONFIG || id==USECONFIG || id==CANCELCONFIG)
        ? -1 : action_icon_kind(s,id);
    const char *help=id==CANCEL?"Stop current job (see Keyboard shortcuts)":id==RUN?"Run program (see Keyboard shortcuts)":
        id==BUILD?"Build (see Keyboard shortcuts)":id==SAVE?"Save (Right Amiga S)":id==AGENT?"Start agent (see Keyboard shortcuts)":s;
    Object *o;
    if(kind>=0) o=action_icon(kind,help);
    else o = TextObject, ButtonFrame, MUIA_Font, bodyfont ? (ULONG)bodyfont : MUIV_Font_Button,
           MUIA_InnerTop, 4, MUIA_InnerBottom, 4, MUIA_Background, MUII_ButtonBack, MUIA_InputMode,
           MUIV_InputMode_RelVerify, MUIA_Text_Contents, s, MUIA_Text_PreParse, "\33c",
           (id==SAVEBUILD || id==SAVECONFIG)?MUIA_FixWidthTxt:TAG_IGNORE,"Save build command",
           MUIA_Text_SetMax,(id==USECONFIG || id==CANCELCONFIG),
           MUIA_CycleChain, 1, End;
    if (!o) return NULL;
    if (id == SAVECONFIG || id == USECONFIG || id == CANCELCONFIG)
    {
        char key = id == SAVECONFIG ? 's' : id == USECONFIG ? 'u' : 'c';
        SetAttrs(o, MUIA_ControlChar, key, MUIA_Text_HiChar, key, TAG_DONE);
    }
    notify(o, MUIA_Pressed, FALSE, id);
    return o;
}
/* Text actions stretch in form grids; fixed-size toolbar icons do not. */
static Object *form_button(const char *text,int id)
{
 Object *o=TextObject,ButtonFrame,MUIA_Font,bodyfont?(ULONG)bodyfont:MUIV_Font_Button,
  MUIA_InnerTop,4,MUIA_InnerBottom,4,MUIA_Background,MUII_ButtonBack,
  MUIA_InputMode,MUIV_InputMode_RelVerify,MUIA_Text_Contents,text,MUIA_Text_PreParse,"\33c",
  MUIA_Text_SetMax,FALSE,MUIA_CycleChain,1,End;
 if(o)notify(o,MUIA_Pressed,FALSE,id);return o;
}
static Object *compact_button(const char *help,int id,int kind,int size)
{
    Object *o=action_icon_sized(kind,help,size);
    if(o)notify(o,MUIA_Pressed,FALSE,id);
    return o;
}
static int light_editor;
#include "input_cursor_ui.h"
static Object *entry(unsigned max)
{
    if(!entry_class)entry_class=__termic_mui_class(MUIMasterBase,NULL,MUIC_String,NULL,
        sizeof(struct InputCaret),(APTR)entry_dispatch);
    if(!entry_class)return NULL;
    return NewObject(entry_class->mcc_Class,NULL, StringFrame, MUIA_Font, bodyfont ? (ULONG)bodyfont : MUIV_Font_Normal,
           MUIA_String_MaxLen, max, MUIA_CycleChain, 1, TAG_DONE);
}
static Object *list(Object **o)
{
    return ListviewObject, MUIA_Listview_List,
           *o = ListObject, InputListFrame, MUIA_Font, bodyfont ? (ULONG)bodyfont : MUIV_Font_List,
           o == &files ? MUIA_Background : TAG_IGNORE, light_editor?"2:rffffffff,ffffffff,ffffffff":"2:r00000000,00000000,00000000",
           o == &files && !light_editor ? MUIA_List_Format : TAG_IGNORE,
           "P=\33" "3", /* Workbench shine pen stays readable without an RGB allocation. */
           MUIA_List_ConstructHook, MUIV_List_ConstructHook_String, MUIA_List_DestructHook,
           MUIV_List_DestructHook_String, End, End;
}
/* Register on the active editor itself: MUI delivers active-object handlers
 * before other objects, regardless of a title bar handler's priority.
 * Each class owns its handler; unhandled events pass to TextEditor's node. */
static Object *change_text,*broadcast_text,*message_editor,*recovery_text,*schedule_body,*git_review_patch;
static struct MUI_CustomClass *keyeditor_class;
static void dispose_input_classes(void)
{
    if(keyeditor_class)__termic_mui_unclass(MUIMasterBase,keyeditor_class);
    if(entry_class)__termic_mui_unclass(MUIMasterBase,entry_class);
    entry_class=keyeditor_class=NULL;
}
static void guide_pointer_event(struct IntuiMessage *im);
static int guide_key_event(struct IntuiMessage *im);
#include "panel_prefs.h"
static struct PanelPrefs panels=PANEL_DEFAULTS;
static Object *metrics;
#include "editor_palette_ui.h"
static ULONG keyeditor_dispatch(__reg("a0") struct IClass *cl,
                                __reg("a2") Object *obj, __reg("a1") Msg msg)
{
    struct KeyEditorData *d=obj?INST_DATA(cl,obj):NULL;
    switch(msg->MethodID) {
    case OM_NEW:
        obj=(Object *)DoSuperMethodA(cl,obj,msg);
        if(obj) {
            struct TagItem *scan=((struct opSet *)msg)->ops_AttrList,*t;unsigned i;
            d=INST_DATA(cl,obj);memset(d,0,sizeof(*d));
            while((t=editor_next_tag(&scan))!=NULL){
                if(t->ti_Tag==MUIA_Termic_DarkEditor)d->dark=!!t->ti_Data;
                if(t->ti_Tag==MUIA_TextEditor_ReadOnly)d->editable=!t->ti_Data;
            }
            for(i=0;i<EDITOR_COLOR_COUNT;i++)d->pens[i]=2;
            SetAttrs(obj,MUIA_TextEditor_ColorMap,d->pens,MUIA_TextEditor_RGBMode,FALSE,TAG_DONE);
        }
        return (ULONG)obj;
    case MUIM_GetConfigItem:
        {
            struct MUIP_GetConfigItem *cfg=(struct MUIP_GetConfigItem *)msg;
            if(cfg->id==TERMIC_TE_BLINK){
                *cfg->storage=(ULONG)(d->editable?&caret_speed:&caret_off);
                return TRUE;
            }
            if(cfg->id==TERMIC_TE_CURSOR_COLOR && !light_editor && d->dark && d->editable){
                *cfg->storage=(ULONG)caret_cyan;
                return TRUE;
            }
            break;
        }
    case MUIM_Show:
        {
            ULONG shown=DoSuperMethodA(cl,obj,msg);
            if(obj==cli_output)terminal_cursor.shown=cli_relayout=!!shown;
            return shown;
        }
    case MUIM_Hide:
        if(obj==cli_output){terminal_cursor_stop(0);terminal_cursor.shown=0;}
        break;
    case MUIM_GoInactive:
        if(obj==cli_output)terminal_cursor_stop(1);
        break;
    case MUIM_Termic_Blink:
        if(obj==cli_output && terminal_cursor.blink.running){
            if(value(obj,MUIA_TextEditor_AreaMarked) || !(_window(obj)->Flags&WFLG_WINDOWACTIVE))
                terminal_cursor_stop(1);
            else{
                terminal_cursor.blink.lit=!terminal_cursor.blink.lit;
                terminal_cursor_redraw(obj);
            }
        }
        return 0;
    case MUIM_Draw:
        {
            ULONG result=DoSuperMethodA(cl,obj,msg);
            if(obj==cli_output && terminal_cursor.shown)terminal_cursor_paint(obj);
            return result;
        }
    case OM_SET:
        return editor_palette_set(cl,obj,(struct opSet *)msg,d);
    case MUIM_TextEditor_InsertText:
        {
            struct MUIP_TextEditor_InsertText copy=*(struct MUIP_TextEditor_InsertText *)msg;
            char *text=editor_color_text(copy.text,d->dark);ULONG result;
            if(!text)return FALSE;
            copy.text=text;result=DoSuperMethodA(cl,obj,(Msg)&copy);free(text);return result;
        }
    case MUIM_TextEditor_SetBlock:
        {
            struct MUIP_TextEditor_SetBlock copy=*(struct MUIP_TextEditor_SetBlock *)msg;
            if((copy.operation&MUIF_TextEditor_SetBlock_Color) && (copy.value&0xff000000UL)==0xff000000UL)
                copy.value=editor_color_index(copy.value);
            return DoSuperMethodA(cl,obj,(Msg)&copy);
        }
    case MUIM_Setup:
        if(!DoSuperMethodA(cl,obj,msg))return FALSE;
        editor_palette_setup(obj,d);
        memset(&d->events,0,sizeof(d->events));
        d->events.ehn_Object=obj;d->events.ehn_Class=cl;
        d->events.ehn_Priority=20;d->events.ehn_Events=IDCMP_RAWKEY;
        if(obj==guide_text)d->events.ehn_Events|=IDCMP_MOUSEBUTTONS|IDCMP_INACTIVEWINDOW;
        DoMethod(_win(obj),MUIM_Window_AddEventHandler,&d->events);return TRUE;
    case MUIM_Cleanup:
        {
            ULONG result;
            if(obj==cli_output){terminal_cursor_stop(0);terminal_cursor.shown=0;}
            DoMethod(_win(obj),MUIM_Window_RemEventHandler,&d->events);
            result=DoSuperMethodA(cl,obj,msg);editor_palette_cleanup(d);return result;
        }
    case MUIM_HandleEvent:
        {
            struct IntuiMessage *im=((struct MUIP_HandleEvent *)msg)->imsg;
            if(im && obj==guide_text && (im->Class==IDCMP_MOUSEBUTTONS || im->Class==IDCMP_INACTIVEWINDOW)) {
                /* Let TextEditor map the pointer through its font, wrapping
                 * and scroll position, then inspect its logical cursor. Eat
                 * handled input so its own event node cannot process twice. */
                ULONG result=DoSuperMethodA(cl,obj,msg);
                guide_pointer_event(im);return result;
            }
            return im && (guide_key_event(im) || cli_key_event(im) || termic_key_event(im))?MUI_EventHandlerRC_Eat:0;
        }
    }
    return DoSuperMethodA(cl,obj,msg);
}
static Object *editor(Object **o, int readonly)
{
    int wrap=o==&transcript || o==&message_editor || o==&recovery_text ||
        o==&schedule_body || o==&git_review_patch || o==&profile_instructions_editor ||
        o==&workspace_form_description || o==&pv_text || o==&pad_preview || o==&pad_text || o==&rg_description;
    int themed=wrap || o==&cli_output || o==&source || o==&prompts_body ||
        o==&change_text || o==&broadcast_text || o==&guide_text;
    Object *slider;
    Object *g;
    if(!keyeditor_class)keyeditor_class=__termic_mui_class(MUIMasterBase,NULL,MUIC_TextEditor,NULL,
        sizeof(struct KeyEditorData),(APTR)keyeditor_dispatch);
    if(!keyeditor_class)return NULL;
    g = HGroup, Child, *o = NewObject(keyeditor_class->mcc_Class, NULL, InputListFrame, MUIA_Font,
           codefont ? (ULONG)codefont : MUIV_Font_Fixed,
           themed ? MUIA_Background : TAG_IGNORE, light_editor?"2:rffffffff,ffffffff,ffffffff":"2:r00000000,00000000,00000000",
           MUIA_Termic_DarkEditor, themed,
           MUIA_TextEditor_ReadOnly, readonly, MUIA_TextEditor_ActiveObjectOnClick, TRUE,
           (o==&cli_output || o==&output || o==&transcript)?MUIA_TextEditor_UndoLevels:TAG_IGNORE,0,
           MUIA_TextEditor_ImportHook,
           MUIV_TextEditor_ImportHook_Plain, MUIA_TextEditor_ExportHook,
           MUIV_TextEditor_ExportHook_NoStyle, MUIA_TextEditor_PasteColors, FALSE,
           MUIA_TextEditor_WrapMode, wrap ? MUIV_TextEditor_WrapMode_SoftWrap : MUIV_TextEditor_WrapMode_NoWrap,
           MUIA_TextEditor_WrapBorder, 0, MUIA_CycleChain, 1, End,
           Child, slider = ScrollbarObject, End, End;
    set(*o, MUIA_TextEditor_Slider, slider);
    return g;
}
static void editor_readonly(Object *o, int readonly)
{
    /* TextEditor clears click-to-focus when ReadOnly is set, but does not
     * restore it when unlocked. Logs also need focus for selection/copy. */
    SetAttrs(o, MUIA_TextEditor_ReadOnly, readonly,
             MUIA_TextEditor_ActiveObjectOnClick, TRUE, TAG_DONE);
}
static void source_editor_status(void)
{
    char title[224];
    int readonly=value(source,MUIA_TextEditor_ReadOnly);
    snprintf(title,sizeof(title),"%s%s%s",value(source,MUIA_TextEditor_HasChanged)?"* ":"",
             *opened?opened:"No file selected",readonly?" (read only)":"");
    set(filename,MUIA_Text_Contents,title);
    set(editor_save,MUIA_Disabled,readonly || !source_loaded || !*current || !*opened);
    set(compact_save,MUIA_Disabled,readonly || !source_loaded || !*current || !*opened);
    set(source,MUIA_ShortHelp,readonly?
        "Read only while this workspace is busy or the file cannot be loaded.":
        "Click here to edit code. Save with the floppy icon, F8 or Right-Amiga-S. * marks unsaved changes.");
}
static void message(const char *s)
{
    static char help[1024];
    snprintf(help,sizeof(help),"%s",s);
    SetAttrs(status,MUIA_Text_Contents,s,MUIA_ShortHelp,help,TAG_DONE);
}
#include "cli_ui.h"
static ULONG cli_key_event(struct IntuiMessage *im){return cli_view_keys(im);}
static void update_diagnostics(const char *text,int append)
{
    int i,keep,previous=diagnostic_count,selected;
    if(!diagnostic_list)return;
    if(!append)memset(&diagnostic_cursor,0,sizeof(diagnostic_cursor));
    keep=diagnostic_cursor.complete;
    diagnostic_count=diagnostics_update(text,diagnostic_rows,DIAGNOSTIC_MAX,&diagnostic_cursor);
    if(keep==previous && keep==diagnostic_count)return;
    selected=value(diagnostic_list,MUIA_List_Active);
    set(diagnostic_list,MUIA_List_Quiet,TRUE);
    if(!append)DoMethod(diagnostic_list,MUIM_List_Clear);
    else if(previous>keep)DoMethod(diagnostic_list,MUIM_List_Remove,keep);
    for(i=keep;i<diagnostic_count;i++)
        DoMethod(diagnostic_list,MUIM_List_InsertSingle,diagnostic_rows[i].message,MUIV_List_Insert_Bottom);
    if(append && selected>=0 && selected<diagnostic_count)
        SetAttrs(diagnostic_list,MUIA_NoNotify,TRUE,MUIA_List_Active,selected,TAG_DONE);
    set(diagnostic_list,MUIA_List_Quiet,FALSE);
}
static void job_output(const char *text)
{
    size_t length=strlen(text),old=shown_size;
    int append=shown_output && length>=old && !memcmp(shown_output,text,old);
    if(append && length==old)return;
    /* Retain one buffer and copy just the newly arrived log bytes. */
    if(length>=shown_capacity){
        size_t capacity=length+4096;
        char *grown=realloc(shown_output,capacity);
        if(grown){shown_output=grown;shown_capacity=capacity;}
    }
    set(output,MUIA_TextEditor_Quiet,TRUE);
    if(append)
        DoMethod(output,MUIM_TextEditor_InsertText,text+old,MUIV_TextEditor_InsertText_Bottom);
    else set(output, MUIA_TextEditor_Contents, text);
    set(output,MUIA_TextEditor_Quiet,FALSE);
    if(length<shown_capacity){
        size_t start=append?old:0;
        memcpy(shown_output+start,text+start,length-start+1);shown_size=length;
    }else{free(shown_output);shown_output=NULL;shown_size=shown_capacity=0;}
    update_diagnostics(text,append);
}
static int exists(const char *p)
{
    BPTR l = Lock((STRPTR)p, ACCESS_READ);
    if (!l)
        return 0;
    UnLock(l);
    return 1;
}
static int mkdir_safe(const char *p)
{
    BPTR l = CreateDir((STRPTR)p);
    if (l)
    {
        UnLock(l);
        return 1;
    }
    return exists(p);
}
static void join(char *out, const char *dir, const char *name)
{
    snprintf(out, PATH_SIZE, "%s/%s", dir, name);
}
static int busy(const char *p)
{
    char path[PATH_SIZE];
    int i;
    for (i = 0; i < 16; i++)
        if (jobs[i].active && !strcmp(jobs[i].path, p))
            return 1;
    join(path, p, ".busy");
    if(exists(path)) return 1;
    join(path,p,".launch");if(exists(path))return 1;
    join(path,p,".mcp-lock");if(exists(path))return 1;
    join(path,p,".queued");return exists(path);
}
static void content(Object *o, const char *p, const char *fallback)
{
    char *owned=NULL;
    const char *s;
    int valid;
    /* The log views own their snapshots. Borrow them for this synchronous
     * paint instead of allocating another copy of each workspace log. */
    if(o==transcript || o==output)
        s=log_view_read(o==transcript?&agent_view:&log_view,&view_store,p,o==output);
    else {
        owned=read_text(p, o == source ? SOURCE_LIMIT : o == prompt ? 8192 : RESPONSE_LIMIT);
        s=owned;
    }
    valid=(o!=source && o!=prompt) || s!=NULL || !exists(p);
    if (o == source && s && strchr(s, 27))
    {
        s = NULL;
        valid = 0;
    }
    if (o == source)
        source_loaded = valid;
    if (o == prompt)
        prompt_loaded = valid;
    if (!valid && (o == source || o == prompt))
    {
        fallback = "File could not be loaded (binary/escape codes, unreadable or above the editor "
                   "size limit).";
        editor_readonly(o, TRUE);
    }
    if (o == source)
    {
        char *styled = syntax_colours(s ? s : fallback, syntax_language(p));
        set(o, MUIA_TextEditor_Contents, styled ? styled : (s ? s : fallback));
        free(styled);
        set(o, MUIA_TextEditor_Pen, 0xffe6edf3UL);
    }
    else if (o == transcript)
    {
        char logpath[PATH_SIZE], *styled;const char *log;
        int replace;
        join(logpath, current, "job.log");
        log = log_view_read(&log_view,&view_store,logpath,1);
        activity_clear(&activity);
        styled = activity_update(&activity, s ? s : fallback, log ? log : "", &replace);
        if(styled){activity_agent_revision=agent_view.revision;activity_log_revision=log_view.revision;}
        set(o, MUIA_TextEditor_Contents, styled ? styled : "");
        free(styled);
    }
    else if (o == output)
        job_output(s ? s : fallback);
    else
        set(o, MUIA_TextEditor_Contents, s ? s : fallback);
    if (o == transcript)
    {
        transcript_pending = 0;
        activity_scroll_bottom(o);
    }
    free(owned);
    set(o, MUIA_TextEditor_HasChanged, FALSE);
}
static int save_editor(Object *o, const char *name, unsigned long limit)
{
    char path[PATH_SIZE], *s;
    int ok;
    if (!*current || busy(current) || (o == source && !source_loaded) ||
        (o == prompt && !prompt_loaded))
    {
        message("Workspace is busy. Wait or cancel before saving.");
        return 0;
    }
    join(path, current, name);
    s = (char *)DoMethod(o, MUIM_TextEditor_ExportText);
    if (!s)
        return 0;
    ok = save_text(path, s, limit);
    FreeVec(s);
    if (ok)
        set(o, MUIA_TextEditor_HasChanged, FALSE);
    else
        message("Save failed. Previous file is preserved; check size and free disk space.");
    return ok;
}
static int save_current(void)
{
    if (*opened && value(source, MUIA_TextEditor_HasChanged) &&
        !save_editor(source, opened, SOURCE_LIMIT))
        return 0;
    if (value(prompt, MUIA_TextEditor_HasChanged) && !save_editor(prompt, "task.txt", 8192))
        return 0;
    return 1;
}
static void arm_timer(void);
static void message_completed(const char *path,int result);
static void message_tick(void);
static int messages_pending(void);
static int any_jobs(void),access_busy(void),flow_pending(void),schedules_pending(void);
static ULONG schedule_delay(void);
static void schedule_tick(void),schedule_completed(const char *,int);
static int message_host_job(const char *path);
static int search_running(void);
static void search_tick(void);
static int worker_registered(const char *path)
{
    unsigned long hash = 5381;
    char portname[40];
    const char *p;
    struct MsgPort *port;
    for (p = path; *p; p++)
        hash = hash * 33 + (unsigned char)*p;
    sprintf(portname, "TermicJob.%08lx", hash);
    Forbid();
    port = FindPort((STRPTR)portname);
    Permit();
    return port != NULL;
}
static void attach_job(const char *path)
{
    int i, free_slot = -1;
    if (!worker_registered(path))
        return;
    for (i = 0; i < 16; i++)
    {
        if (jobs[i].active && !strcmp(jobs[i].path, path))
            return;
        if (!jobs[i].active)
            free_slot = i;
    }
    if (free_slot >= 0)
    {
        strcpy(jobs[free_slot].path, path);
        jobs[free_slot].active = 1;
        jobs[free_slot].host = 1; /* Unknown reattached action: conservatively reserve relay. */
        jobs[free_slot].polls = 0;
        arm_timer();
    }
}
static int internal_name(const char *n)
{
    return !strcmp(n, "name.txt") || !strcmp(n, "state.txt") || workspace_session_file(n) ||
           !strcmp(n, "last-prompt.txt") || !strcmp(n, "commit.txt") || !strcmp(n, "command.txt") || !strcmp(n, "transcript.txt");
}
static int managed_path(const char *p)
{
    const char *s = p;
    if ((strncmp(p, project_root, strlen(project_root)) || p[strlen(project_root)] != '/') &&
        (strncmp(p, starter_project, strlen(starter_project)) ||
         (p[strlen(starter_project)] && p[strlen(starter_project)] != '/')))
        return 0;
    for (; *s; s++)
        if (!((*s >= 'a' && *s <= 'z') || (*s >= 'A' && *s <= 'Z') || (*s >= '0' && *s <= '9') ||
              strchr(":/_-", *s)))
            return 0;
    return strlen(p) < PATH_SIZE - 184;
}
static char *read_value(const char *path, unsigned limit)
{
    char *s = read_text(path, limit);
    unsigned i;
    if (s)
    {
        s[strcspn(s, "\r\n")] = 0;
        for (i = 0; s[i]; i++)
            if ((unsigned char)s[i] < 32 || (unsigned char)s[i] == 155)
                s[i] = ' ';
    }
    return s;
}
static void task_label(const char *p, int index, char *labeltext, unsigned size)
{
    char path[PATH_SIZE], *name, *state;
    join(path, p, "name.txt");
    name = read_value(path, 120);
    join(path, p, "state.txt");
    state = read_value(path, 32);
    if(state && *state && strcmp(state,"Ready"))
        snprintf(labeltext,size,"%s [%s]",name?name:(index?"Task":"Main workspace"),state);
    else snprintf(labeltext,size,"%s",name?name:(index?"Task":"Main workspace"));
    free(name);
    free(state);
}
static void navigation_update(const char *path);
static void navigation_select_current(void);
static void task_row(const char *p) { navigation_update(p); }
static struct ViewCatalog *catalog_build;
static void scan_files(const char *dir, const char *prefix, int depth)
{
    BPTR l;
    struct FileInfoBlock *f;
    char path[PATH_SIZE], rel[184];
    if (depth > 6 || file_count >= MAX_ITEMS)
        return;
    catalog_record(catalog_build,dir);
    l = Lock((STRPTR)dir, ACCESS_READ);
    if (!l)
    {
        if(catalog_build)catalog_build->complete=0;
        return;
    }
    f = AllocDosObject(DOS_FIB, NULL);
    if (f && Examine(l, f)) {
        while (ExNext(l, f) && file_count < MAX_ITEMS)
        {
            if ((f->fib_FileName[0] == '.' && strcmp(f->fib_FileName, ".agents") && strcmp(f->fib_FileName, ".termic-version")) || internal_name(f->fib_FileName) ||
                !strcmp(f->fib_FileName, "task.txt") ||
                !strcmp(f->fib_FileName, "build-command.txt") || !strcmp(f->fib_FileName, "Tasks"))
                continue;
            if (strlen(prefix) + strlen(f->fib_FileName) + 2 >= sizeof(rel))
                continue;
            sprintf(rel, "%s%s", prefix, f->fib_FileName);
            if (f->fib_DirEntryType == ST_USERDIR)
            {
                char sub[184];
                join(path, dir, f->fib_FileName);
                if (strlen(rel) > 180)
                    continue;
                sprintf(sub, "%s/", rel);
                scan_files(path, sub, depth + 1);
            }
            else if (f->fib_DirEntryType == ST_FILE && source_name(rel))
            {
                if(catalog_build)strcpy(catalog_build->names[file_count++],rel);
                else strcpy(file_names[file_count++],rel);
            }
        }
        if(file_count<MAX_ITEMS && IoErr()!=ERROR_NO_MORE_ENTRIES && catalog_build)catalog_build->complete=0;
    }else if(catalog_build)catalog_build->complete=0;
    if (f)
        FreeDosObject(DOS_FIB, f);
    UnLock(l);
}
static int file_order(const void *left,const void *right)
{
    const unsigned char *a=left,*b=right;
    while(*a && tolower(*a)==tolower(*b)){a++;b++;}
    return tolower(*a)-tolower(*b);
}
static void select_open_file(void)
{
    int i;
    for(i=0;i<file_count;i++)if(workspace_name_equal(file_names[i],opened))break;
    SetAttrs(files,MUIA_NoNotify,TRUE,MUIA_List_Active,
             i<file_count?i:MUIV_List_Active_Off,TAG_DONE);
}
static void refresh_files_mode(int cached)
{
    struct ViewCatalog *catalog=cached?catalog_get(&view_store,current):NULL;
    int i,previous=file_count;
    if(catalog)file_count=catalog->count;
    else {
        file_count=0;
        catalog=calloc(1,sizeof(*catalog));catalog_build=catalog;
        if(catalog)catalog->complete=1;
        scan_files(current,"",0);catalog_build=NULL;
        qsort(catalog?catalog->names:file_names,file_count,sizeof(file_names[0]),file_order);
        if(catalog){catalog->count=file_count;catalog_put(&view_store,current,catalog);}
    }
    /* Refresh still scans disk. Leave the list and its scroll position alone
     * when the same paths came back in a different directory order. */
    if(catalog){
        if(previous==file_count){
            for(i=0;i<file_count;i++)if(strcmp(file_names[i],catalog->names[i]))break;
            if(i==file_count){free(catalog);return;}
        }
        memcpy(file_names,catalog->names,file_count*sizeof(file_names[0]));
        free(catalog);
    }
    loading=1;
    DoMethod(files,MUIM_KillNotify,MUIA_List_Active);
    set(files,MUIA_List_Quiet,TRUE);
    DoMethod(files,MUIM_List_Clear);
    for(i=0;i<file_count;i++)DoMethod(files,MUIM_List_InsertSingle,file_names[i],MUIV_List_Insert_Bottom);
    select_open_file();
    set(files,MUIA_List_Quiet,FALSE);
    notify(files, MUIA_List_Active, MUIV_EveryTime, FILESEL);
    loading = 0;
}
/* Explicit refresh and completed builds always enumerate the source drawer. */
static void refresh_files(void){refresh_files_mode(0);}
static void load_source(const char *name,int running)
{
    char path[PATH_SIZE];
    strcpy(opened, name);
    select_open_file();
    join(path, current, name);
    content(source, path, "");
    editor_readonly(source, running || !source_loaded);
    source_editor_status();
}
#include "editor_tabs_ui.h"
#include "agent_tabs_ui.h"
#include "conversation_ui.h"
static void status_refresh(void);
static void workspace_heading(void)
{
    char path[PATH_SIZE],title[260],*name=NULL;
    const char *task="Main workspace";
    if(strcmp(current,project)) {
        join(path,current,"name.txt");
        name=read_value(path,120);
        task=name && *name?name:FilePart(current);
    }
    snprintf(title,sizeof(title),"\33b%s\33n / %s",workspace_title,task);
    agent_tabs_render(task);
    SetAttrs(heading,MUIA_Text_Contents,title,MUIA_ShortHelp,current,TAG_DONE);
    free(name);
}
static void profiles_picker_refresh(void);
static void load_workspace(const char *p)
{
    char path[PATH_SIZE];
    int running;

    remember_editor();
    strcpy(current, p);
    cli_view_select(p);
    set(cli_directory,MUIA_Text_Contents,current);
    set(cli_directory,MUIA_ShortHelp,current);
    attach_job(p);
    profiles_picker_refresh();
    save_text(APP_FILE(last,"last-workspace"), p, PATH_SIZE);
    *opened = 0;
    refresh_files_mode(1);
    running=busy(current);
    restore_editor(running);
    join(path, current, "task.txt");
    content(prompt, path, "");
    chat_display(chat_read(current));
    status_refresh();
    join(path, current, "build-command.txt");
    {
        char *s = read_text(path, 512);
        set(buildcommand, MUIA_String_Contents,
            s ? s : "vc +aos68k -cpu=68020 -O1 main.c -o Program.new -lamiga");
        free(s);
    }
    join(path, current, "job.log");
    content(output, path, "Build output and explicit shell commands appear here.");
    navigation_select_current();
    workspace_heading();
    editor_readonly(prompt, running || !prompt_loaded);
    message(running ? "Running in this workspace. Other workspaces remain available."
                          : "Auto-save on file or task switch.");
}
static void scan_drawers(const char *base, char paths[][PATH_SIZE], int *count)
{
    BPTR l;
    struct FileInfoBlock *f;
    char path[PATH_SIZE];
    *count = 0;
    l = Lock((STRPTR)base, ACCESS_READ);
    if (!l)
        return;
    f = AllocDosObject(DOS_FIB, NULL);
    if (f && Examine(l, f))
        while (ExNext(l, f) && *count < MAX_ITEMS)
        {
            if (f->fib_DirEntryType != ST_USERDIR || f->fib_FileName[0] == '.')
                continue;
            if(strlen(base)+strlen(f->fib_FileName)+2>=sizeof(path))continue;
            join(path, base, f->fib_FileName);
            if (strcmp(base,APP_PROFILES) && !managed_path(path))
                continue;
            strcpy(paths[*count], path);
            ++*count;
        }
    if (f)
        FreeDosObject(DOS_FIB, f);
    UnLock(l);
}
#include "navigation_ui.h"
static void scan_tasks(void)
{
    char path[PATH_SIZE], *name;int i;
    join(path,project,"name.txt");name=read_value(path,120);
    snprintf(workspace_title,sizeof(workspace_title),"%s",name && *name?name:FilePart(project));
    free(name);
    join(path,project,"Tasks");scan_drawers(path,task_paths,&task_count);
    memmove(task_paths+1,task_paths,task_count*PATH_SIZE);
    strcpy(task_paths[0],project);task_count++;
    for(i=0;i<task_count;i++)attach_job(task_paths[i]);
}
static void load_tasks(void)
{
    scan_tasks();navigation_expand(project,1);navigation_rebuild();load_workspace(project);
}
/* Refresh the hierarchy after MCP writes without reloading either editor. */
static void refresh_mcp_tasks(void)
{
    if(!*project)return;
    scan_tasks();navigation_rebuild();
}
static void navigation_activate(void)
{
    struct NavigationRow *row=navigation_row(value(navigation,MUIA_List_Active));
    char destination[PATH_SIZE],parent[PATH_SIZE];
    if(loading || !row)return;
    strcpy(destination,row->path);strcpy(parent,project_paths[row->project_index]);
    if(!strcmp(destination,current))return;
    if(!save_current()){navigation_select_current();return;}
    /* The sibling list is refreshed on creation and MCP updates. The
     * destination worker is still checked by load_workspace on each visit. */
    if(strcmp(project,parent)){strcpy(project,parent);scan_tasks();}
    if(!navigation_is_expanded(project)){navigation_expand(project,1);navigation_rebuild();}
    load_workspace(destination);
}
static void navigation_event(ULONG id)
{
    if(id==NAV_SELECT)navigation_activate();
    else if(id==NAV_TOGGLE)navigation_toggle_pending();
    else if(id==NAV_FILTER)navigation_rebuild();
    else navigation_organise(id);
}
static void scan_projects(void)
{
    int i, have_starter = 0;
    BPTR starter_lock, project_lock;
    loading = 1;
    scan_drawers( project_root, project_paths, &project_count);
    /* A saved physical drawer can name the same project as our assign path. */
    starter_lock = Lock((STRPTR)starter_project, ACCESS_READ);
    for (i = 0; starter_lock && i < project_count; i++)
    {
        project_lock = Lock((STRPTR)project_paths[i], ACCESS_READ);
        if (project_lock)
        {
            if (SameLock(starter_lock, project_lock) == LOCK_SAME) have_starter = 1;
            UnLock(project_lock);
        }
    }
    if (starter_lock) UnLock(starter_lock);
    if (!have_starter && project_count < MAX_ITEMS)
    {
        memmove(project_paths + 1, project_paths, project_count * PATH_SIZE);
        strcpy(project_paths[0], starter_project);
        project_count++;
    }
    loading = 0;
}
static void load_projects(void)
{
    scan_projects();
    strcpy(project,project_paths[0]);
    load_tasks();
}
/* Clone only regular editable files. Never follow links or copy credentials,
 * build products, Git internals or active job state into a new task. */
static int clone_sources(const char *from, const char *to, int depth)
{
    BPTR l;
    struct FileInfoBlock *f;
    char src[PATH_SIZE], dst[PATH_SIZE];
    int ok = 1;
    char *text;
    if (depth > 6)
        return 0;
    l = Lock((STRPTR)from, ACCESS_READ);
    if (!l)
        return 0;
    f = AllocDosObject(DOS_FIB, NULL);
    if (!f || !Examine(l, f))
        ok = 0;
    else
        while (ok && ExNext(l, f))
        {
            if ((f->fib_FileName[0] == '.' && strcmp(f->fib_FileName, ".agents") && strcmp(f->fib_FileName, ".termic-version")) || internal_name(f->fib_FileName) ||
                !strcmp(f->fib_FileName, "Tasks") || !strcmp(f->fib_FileName, "name.txt") ||
                !strcmp(f->fib_FileName, "transcript.txt") ||
                !strcmp(f->fib_FileName, "command.txt"))
                continue;
            if (strlen(from) + strlen(f->fib_FileName) + 2 >= PATH_SIZE ||
                strlen(to) + strlen(f->fib_FileName) + 2 >= PATH_SIZE)
            {
                ok = 0;
                break;
            }
            join(src, from, f->fib_FileName);
            join(dst, to, f->fib_FileName);
            if (f->fib_DirEntryType == ST_USERDIR)
                ok = mkdir_safe(dst) && clone_sources(src, dst, depth + 1);
            else if (f->fib_DirEntryType == ST_FILE && (source_name(f->fib_FileName) || (depth==3 && !strcmp(f->fib_FileName,".termic-version"))))
            {
                text = read_text(src, SOURCE_LIMIT);
                ok = text && save_text(dst, text, SOURCE_LIMIT);
                free(text);
            }
        }
    if (f)
        FreeDosObject(DOS_FIB, f);
    UnLock(l);
    return ok;
}
static char an_reply[40];
static void arm_timer(void)
{
    ULONG slice=search_running()?10000:500000;
    if (!timer_io)return;
    if(!*an_reply && !search_running() && !any_jobs() && !colour_pending && !messages_pending() && !access_busy() && !flow_pending() && schedules_pending())
        slice=schedule_delay();
    /* A scheduled wake-up must not delay a newly started build or search. */
    if(timer_pending){
        if(slice>=timer_slice)return;
        AbortIO((struct IORequest *)timer_io);WaitIO((struct IORequest *)timer_io);timer_pending=0;
    }
    timer_io->tr_node.io_Command = TR_ADDREQUEST;
    timer_slice=slice;
    timer_io->tr_time.tv_secs=slice/1000000UL;
    timer_io->tr_time.tv_micro=slice%1000000UL;
    SendIO((struct IORequest *)timer_io);
    timer_pending = 1;
}
static int any_jobs(void)
{
    int i;
    for (i = 0; i < 16; i++)
        if (jobs[i].active)
            return 1;
    return 0;
}
static int host_job_active(void)
{
    struct MsgPort *port;int i,local=0,remote=0,limit=relay_capacity();char name[40];
    for(i=0;i<16;i++)if(jobs[i].active && jobs[i].host)local++;
    Forbid();port=FindPort((STRPTR)"TermicCodexRelay");
    for(i=0;i<4;i++){sprintf(name,"TermicHostSlot.%d",i);if(FindPort((STRPTR)name))remote++;}
    Permit();return port!=NULL || local>=limit || remote>=limit;
}
static int launch_at(const char *target, const char *action, int page)
{
    char path[PATH_SIZE], line[512];
    BPTR in, out;
    int i,host=(!strcmp(action,"--agent") && task_uses_relay(target)) ||
        (!strcmp(action,"--message") && message_host_job(target));
    if(host && host_job_active()) {message("Host worker limit reached. Queue this task or wait for a free slot.");return 0;}
    if (busy(target))
    {
        message("A job is already running in this workspace.");
        return 0;
    }
    for (i = 0; i < 16 && jobs[i].active; i++)
        ;
    if (i == 16)
    {
        message("All 16 worker slots are in use.");
        return 0;
    }
    join(path, target, ".result");
    DeleteFile((STRPTR)path);
    join(path, target, "job.log");
    out = Open((STRPTR)path, MODE_READWRITE);
    in = Open((STRPTR) "NIL:", MODE_OLDFILE);
    if (!out || !in)
    {
        if (out)
            Close(out);
        if (in)
            Close(in);
        message("Cannot open job log.");
        return 0;
    }
    SetFileSize(out, 0, OFFSET_BEGINNING);
#ifndef TERMIC_AGENT_EXEC
#define TERMIC_AGENT_EXEC "Termic:TermicAgent"
#endif
    snprintf(line, sizeof(line), "Stack 262144\n%s%s %s --project \"%s\"\n", TERMIC_AGENT_EXEC, app_profile.args, action, target);
    join(path, target, ".job");
    if (!save_text(path, line, 1024))
    {
        Close(in);
        Close(out);
        message("Cannot write worker script.");
        return 0;
    }
    sprintf(line, "Execute \"%s\"", path);
    join(path,target,".launch");
    {BPTR reservation=CreateDir((STRPTR)path);
     if(!reservation) {Close(in);Close(out);message("Cannot reserve task launch.");return 0;}
     UnLock(reservation);}
    if (SystemTags((STRPTR)line, SYS_Input, in, SYS_Output, out, SYS_Asynch, TRUE, TAG_DONE) == -1)
    {
        Close(in);
        Close(out);
        DeleteFile((STRPTR)path);
        message("Cannot launch worker.");
        return 0;
    }
    strcpy(jobs[i].path, target);
    jobs[i].active = 1;
    jobs[i].host = host;
    jobs[i].polls = 0;
    join(path, target, "state.txt");
    save_text(path, "Running", 32);
    task_row(target);
    status_refresh();
    if (!strcmp(target,current)) {
    editor_readonly(source, TRUE);
    editor_readonly(prompt, TRUE);
    if (page >= 0)
        set(pages, MUIA_Group_ActivePage, page);
    job_output("Starting native worker...\n");
    message(page == 0 ? "Agent running. Cyan responses and amber logs appear together."
                      : "Running. You can switch tasks while this worker continues.");
    }
    arm_timer();
    flow_changed();
    return 1;
}
static void launch(const char *action, int page)
{
    if(save_current()) launch_at(current,action,page);
}
/* The field sends a line to the same Shell as direct keyboard input. */
static void cli_submit(void)
{
 char line[1024],wrapped[1024];const char *text=(char *)value(command,MUIA_String_Contents);
 ULONG mode=value(command_mode,MUIA_Cycle_Active);
 int interactive=cli_current && (cli_current->session.flags&CLI_RAW);
 int open_repl=!*text && mode>=2 && !interactive;
 if(mode>=3 && !cli_pi_visible()){cli_view_mode();return;}
 if(!*text && mode<2 && !interactive){cli_view_start();set(win,MUIA_Window_ActiveObject,cli_output);return;}
 if(mode && !interactive){
  if(strlen(text)>950){message("Command is too long.");return;}
  snprintf(wrapped,sizeof(wrapped),"%s %s",mode==1?"SYS:Rexxc/RX":mode==2?"Termic:Tools/MicroPython/micropython":mode==3?"C:Pi python3":"C:Pi",text);text=wrapped;
 }
 if(strlen(text)>1022){message("Command is too long.");return;}
 snprintf(line,sizeof(line),"%s\n",text);
 if(cli_view_input(line,strlen(line))){
  if(open_repl)set(win,MUIA_Window_ActiveObject,cli_output);
  set(command,MUIA_String_Contents,"");
 }
}
/* Follow the latest activity without disturbing a clipboard selection.
 * Catch up to the bottom when the selection is released. */
static void refresh_transcript(void)
{
    char path[PATH_SIZE], *styled;const char *agent,*log;
    int replace;
    if(!chat_file(path,sizeof(path),current,chat_slot,"transcript.txt"))return;
    agent=log_view_read(&agent_view,&view_store,path,0);
    join(path,current,"job.log");log=log_view_read(&log_view,&view_store,path,1);
    if (value(transcript, MUIA_TextEditor_AreaMarked))
    {
        transcript_pending = 1;
        return;
    }
    transcript_pending = 0;
    if(activity.agent && activity.log && activity_agent_revision==agent_view.revision &&
       activity_log_revision==log_view.revision)return;
    /* Backup-and-replace writes briefly remove a file. Keep its last
     * snapshot during that gap, so the combined history is not reset. */
    styled = activity_update(&activity, agent ? agent : (activity.agent ? activity.agent : ""),
                             log ? log : (activity.log ? activity.log : ""), &replace);
    if (!styled) return;
    activity_agent_revision=agent_view.revision;
    activity_log_revision=log_view.revision;
    if (!*styled && !replace) { free(styled); return; }
    if (replace) set(transcript, MUIA_TextEditor_Contents, styled);
    else DoMethod(transcript, MUIM_TextEditor_InsertText, styled,
                  MUIV_TextEditor_InsertText_Bottom);
    set(transcript, MUIA_TextEditor_HasChanged, FALSE);
    activity_scroll_bottom(transcript);
    free(styled);
}
static void poll_jobs(void)
{
    int i,completion;
    char path[PATH_SIZE], *s;
    for (i = 0; i < 16; i++)
        if (jobs[i].active)
        {
            if (!strcmp(current, jobs[i].path))
            {
                refresh_transcript();
                if (log_view.text && shown_log_revision!=log_view.revision)
                {
                        job_output(log_view.text);
                        if (value(pages, MUIA_Group_ActivePage) == 3)
                            set(review, MUIA_TextEditor_Contents, log_view.text);
                        shown_log_revision=log_view.revision;
                }
            }
            join(path, jobs[i].path, ".result");
            s = read_text(path, 32);
            completion=job_watch(worker_registered(jobs[i].path),s!=NULL,&jobs[i].polls);
            if (completion<0)
            {
                jobs[i].active = 0;
                status_refresh();
                join(path,jobs[i].path,"state.txt");save_text(path,"Needs attention",32);
                flow_completed(jobs[i].path,20);
                message_completed(jobs[i].path,20);schedule_completed(jobs[i].path,20);
                task_row(jobs[i].path);
                if (!strcmp(current, jobs[i].path)){
                    int locked=busy(current);
                    editor_readonly(source,locked || !source_loaded);
                    editor_readonly(prompt,locked || !prompt_loaded);
                    message(locked?"Worker exited without a result. Check Recovery for a remaining lock."
                                  :"Worker exited without a result. Check the log before retrying.");
                }
            }
            if (s && completion>0)
            {
                jobs[i].active = 0;
                status_refresh();
                join(path, jobs[i].path, "state.txt");
                save_text(path, atoi(s) == 0 ? "Review" : "Needs attention", 32);
                flow_completed(jobs[i].path,atoi(s));
                message_completed(jobs[i].path,atoi(s));schedule_completed(jobs[i].path,atoi(s));
                task_row(jobs[i].path);
                if (!strcmp(current, jobs[i].path))
                {
                    /* The worker may finish between our log read and result
                     * read. Refresh once more after observing completion. */
                    join(path, current, "job.log");
                    content(output, path, "No output was captured for this job.");
                    editor_readonly(source, !source_loaded);
                    editor_readonly(prompt, !prompt_loaded);
                    message(atoi(s) == 0
                                ? "Job completed successfully. Review changes before running."
                                : "Job failed or was cancelled. See the amber log on Agent.");
                    refresh_transcript();
                    refresh_files();
                    if (*opened && !value(source, MUIA_TextEditor_HasChanged))
                    {
                        join(path, current, opened);
                        content(source, path, "");
                    }
                }
                free(s);
            }
            else free(s);
        }
    editor_recolour();
    flow_tick();message_tick();schedule_tick();
    if (any_jobs() || colour_pending || search_running() || messages_pending() || schedules_pending())
        arm_timer();
}
static void cancel_at(const char *target)
{
    unsigned long hash = 5381;
    const char *p;
    char name[40];
    struct MsgPort *port;
    for (p = target; *p; p++)
        hash = hash * 33 + (unsigned char)*p;
    sprintf(name, "TermicJob.%08lx", hash);
    Forbid();
    port = FindPort((STRPTR)name);
    if (port)
        Signal(port->mp_SigTask, SIGBREAKF_CTRL_C | SIGBREAKF_CTRL_E);
    Permit();
    message(port ? "Cancellation requested. Compiler or network operation will finish unwinding."
                 : "No worker is currently registered for this workspace.");
}
static void cancel(void) {cancel_at(current);}
static void restore_preferences(void)
{
    char *s = read_preference("model", 128);
    if (s)
        s[strcspn(s, "\r\n")] = 0;
    set(model, MUIA_String_Contents, s ? s : "gpt-5-mini");
    free(s);
    s = read_preference("projects-drawer", 180);
    if (s)
        s[strcspn(s, "\r\n")] = 0;
    set(projectdrawer, MUIA_String_Contents, s ? s : project_root);
    set(projectdrawer,MUIA_Disabled,APP_NAMED);
    free(s);
    set(keyfield, MUIA_String_Contents, "");
}
static int write_preference(const char *base, const char *name, const char *text, unsigned limit)
{
    char path[PATH_SIZE];
    int ok;
    join(path, base, name);
    ok = save_text(path, text, limit);
    if (ok && !strcmp(name, "api-key"))
    {
        strcat(path, ".bak");
        DeleteFile((STRPTR)path);
    }
    return ok;
}
static void configure(int permanent)
{
    const char *s = (char *)value(model, MUIA_String_Contents);
    const char *k = (char *)value(keyfield, MUIA_String_Contents);
    const char *drawer = (char *)value(projectdrawer, MUIA_String_Contents);
    char *retained = NULL;
    unsigned i;
    int ok = 1, valid = *drawer && *s;
    for (i = 0; drawer[i]; i++)
        if (!isalnum((unsigned char)drawer[i]) && !strchr(":/_-", drawer[i]))
            valid = 0;
    for (i = 0; s[i]; i++)
        if (isspace((unsigned char)s[i]))
            valid = 0;
    if (!valid)
    {
        message(
            "Enter a model without spaces and a Workspace drawer using letters, digits, : / _ -.");
        return;
    }
    if (!*k)
        k = retained = read_preference("api-key", 512);
    mkdir_safe(APP_ENV);
    /* Validate all fields before writing. Report partial I/O failures honestly. */
    if (permanent)
    {
        ok = write_preference(APP_CONFIG, "model", s, 128);
        if (!APP_NAMED && !write_preference(APP_CONFIG, "projects-drawer", drawer, 180))
            ok = 0;
        if (k && !write_preference(APP_CONFIG, "api-key", k, 512))
            ok = 0;
    }
    if (!write_preference(APP_ENV, "model", s, 128))
        ok = 0;
    if (!APP_NAMED && !write_preference(APP_ENV, "projects-drawer", drawer, 180))
        ok = 0;
    if (k && !write_preference(APP_ENV, "api-key", k, 512))
        ok = 0;
    free(retained);
    set(keyfield, MUIA_String_Contents, "");
    if (ok)
    {
        set(pages, MUIA_Group_ActivePage, 0);
        set(win, MUIA_Window_ActiveObject, prompt);
    }
    message(
        !ok ? "Some preferences could not be written. Check free space and protection, then retry."
        : permanent
            ? "Preferences saved. Restart Termic to use a changed Workspace drawer."
            : "Preferences in use until reboot. Restart Termic for a changed Workspace drawer.");
}
#include "responsive_ui.h"
static int cli_pane_visible(void)
{
    return value(win,MUIA_Window_Open) && (!layout_compact || layout_view==UI_CLI);
}
#include "profiles_ui.h"
static int task_uses_relay(const char *task)
{
    char path[PATH_SIZE],*id;int n;
    join(path,task,"agent-profile");id=read_value(path,31);
    n=profile_find(&profile_live,id?id:PROFILE_DEFAULT);free(id);
    /* Unknown profiles must not bypass serialization. Worker reports the error. */
    return n<0 || profile_is_relay(profile_live.items[n].kind);
}
#include "access_ui.h"
#include "guide_ui.h"
static int icon(const char *p)
{
    struct DiskObject *d;
    int ok = 0;
    IconBase = OpenLibrary((STRPTR) "icon.library", 37);
    if (!IconBase)
        return 20;
    d = GetDefDiskObject(WBTOOL);
    if (d)
    {
        d->do_StackSize = 262144;
        d->do_CurrentX = d->do_CurrentY = NO_ICON_POSITION;
        ok = PutDiskObject((STRPTR)p, d);
        FreeDiskObject(d);
    }
    CloseLibrary(IconBase);
    return ok ? 0 : 20;
}
/* Same lazy, application-owned MUI window pattern as the ZZ8-Bit launcher. */
static Object *about_window;
static void open_about(void)
{
    Object *close_button;
    if (!about_window)
    {
        about_window = ResponsiveWindowObject, MUIA_Window_Title, "About Termic Amiga",
        MUIA_Window_SizeGadget, FALSE, MUIA_Window_NoMenus, TRUE, MUIA_Window_LeftEdge,
        MUIV_Window_LeftEdge_Centered, MUIA_Window_TopEdge, MUIV_Window_TopEdge_Centered,
        WindowContents, VGroup, InnerSpacing(16, 14), MUIA_Group_Spacing, 10, MUIA_Font,
        bodyfont ? (ULONG)bodyfont : MUIV_Font_Normal, Child,
        label("\33c\33bTermic Amiga " TERMIC_VERSION), Child,
        label("\33cNative development workspace for AmigaOS"), Child, TextObject, TextFrame,
        MUIA_Text_Contents,
        "Version: " TERMIC_VERSION "   |   Build date: " TERMIC_VERSION_DATE "\n"
        "Platform: AmigaOS 3.2 / 68020+ / MUI\n\n"
        "Amiga adaptation: Dominic Skilton\n"
        "Development assistance: Codex\n"
        "Original Termic: Simion Agavriloaei and contributors\n\n"
        "Interface: MUI (Stefan Stuntz), TextEditor.mcc contributors\n"
        "Toolchain: VBCC, vasm, vlink and Amiga NDK\n"
        "Libraries and tools: AmiSSL, cJSON, native Git\n"
        "Amiga MCP bridge: geekychris and contributors\n"
        "github.com/geekychris/amiga_mcp\n\n"
        "Source and support: github.com/SkiltonUSA/Termic-Amiga\n"
        "Original project: termic.dev\n"
        "Licence: GNU AGPL v3 or later; dependencies retain their licences.",
        End, Child, HGroup, Child, HVSpace, Child, close_button = button("Close", ABOUTCLOSE),
        Child, HVSpace, End, End, End;
        if (!about_window)
        {
            message("Unable to open About window.");
            return;
        }
        DoMethod(app, OM_ADDMEMBER, about_window);
        notify(about_window, MUIA_Window_CloseRequest, TRUE, ABOUTCLOSE);
        notify(about_window, MUIA_Window_InputEvent, (ULONG) "-repeat esc", ABOUTCLOSE);
        notify(about_window, MUIA_Window_InputEvent, (ULONG) "-repeat return", ABOUTCLOSE);
        set(about_window, MUIA_Window_DefaultObject, close_button);
    }
    set(about_window, MUIA_Window_CloseRequest, FALSE);
    set(about_window, MUIA_Window_Open, TRUE);
    set(about_window, MUIA_Window_Activate, TRUE);
}
#include "prompts_ui.h"
enum { QO_OPEN=6860,QO_FILTER,QO_ACCEPT,QO_CLOSE };
#include "shortcuts_ui.h"
#include "editor_tools_ui.h"
#include "change_review_ui.h"
#include "project_search_ui.h"
#include "taskflow_ui.h"
static int navigation_queue_reserved(const char *path)
{
    int i=flow_find(&task_flow,path);
    return i>=0 && (task_flow.items[i].state==FLOW_QUEUED || task_flow.items[i].state==FLOW_RUNNING);
}
#include "messages_ui.h"
#include "recovery_ui.h"
#include "broadcast_ui.h"
#include "scratchpads_ui.h"
#include "a314_ui.h"
#include "git_ui.h"
#include "repository_group_ui.h"
#include "workspace_form_ui.h"
#include "agent_actions_ui.h"
static void git_task_draft(const char *repository,const char *kind,int number,const char *title)
{
    char name[32],body[600];
    if(workspace_form_window && value(workspace_form_window,MUIA_Window_Open)){
        message("Finish the open Workspace form first.");return;
    }
    snprintf(name,sizeof(name),"%s %d",!strcmp(kind,"issue")?"Issue":"PR",number);
    snprintf(body,sizeof(body),"Review https://github.com/%s/%s/%d\nGitHub title (external text): %s\n",
        repository,!strcmp(kind,"issue")?"issues":"pull",number,title);
    workspace_form_open(4,current);
    if(!workspace_form_window || !value(workspace_form_window,MUIA_Window_Open))return;
    set(workspace_form_title,MUIA_String_Contents,name);
    set(workspace_form_description,MUIA_TextEditor_Contents,body);
    gr_close();
}
#include "images_ui.h"
#include "schedule_ui.h"
#include "schedule_port_ui.h"
#include "comparison_ui.h"
#include "workspace_settings_ui.h"
#include "mirror_ui.h"
#include "source_preview_ui.h"
#include "app_profile_ui.h"
#include "quick_open_ui.h"
static Object *menu_items[NAV_DELETE_TASK + 1], *utility_menus;
static Object *edit_target(void)
{
    Object *active = (Object *)value(win, MUIA_Window_ActiveObject);
    if (active == source || active == prompt || active == output || active == review ||
        active == transcript || active == cli_output)
        return active;
    return NULL;
}
static void menu_enabled(int id, int enabled)
{
    enabled = !!enabled;
    if (value(menu_items[id], MUIA_Menuitem_Enabled) != enabled)
        set(menu_items[id], MUIA_Menuitem_Enabled, enabled);
}
/* Menu paint must not take a trip to disk before every key or mouse event.
 * Commands still call busy() at execution, including external lock markers. */
static int menu_running(void)
{
    int i;
    if (!*current) return 0;
    for (i=0;i<16;i++)
        if (jobs[i].active && !strcmp(jobs[i].path,current)) return 1;
    return worker_registered(current) || navigation_queue_reserved(current);
}
static void update_menus(void)
{
    Object *o = edit_target();
    int writable = o && !value(o, MUIA_TextEditor_ReadOnly);
    int marked = o && value(o, MUIA_TextEditor_AreaMarked);
    int running = menu_running();
    int editable = *current && !running;
    menu_enabled(NAV_DELETE_PROJECT,*project!=0);
    menu_enabled(NAV_DELETE_TASK,*current!=0);
    menu_enabled(NAV_HIDE_PROJECT,*project!=0);
    menu_enabled(NAV_ARCHIVE_PROJECT,*project!=0);
    menu_enabled(NAV_HIDE_TASK,*current!=0);
    menu_enabled(NAV_ARCHIVE_TASK,*current!=0);
    menu_enabled(CUT, writable && marked);
    menu_enabled(COPY, marked);
    menu_enabled(PASTE, writable);
    menu_enabled(ERASE, writable && marked);
    menu_enabled(SELECTALL, o != NULL);
    menu_enabled(UNDO, writable && value(o, MUIA_TextEditor_UndoAvailable));
    menu_enabled(REDO, writable && value(o, MUIA_TextEditor_RedoAvailable));
    menu_enabled(SAVE, editable);
    menu_enabled(BUILD, editable);
    menu_enabled(RUN, editable);
    menu_enabled(AGENT, editable);
    menu_enabled(CANCEL, running);
    menu_enabled(SAVECONFIG, value(pages, MUIA_Group_ActivePage) == 4);
    menu_enabled(USECONFIG, value(pages, MUIA_Group_ActivePage) == 4);
    menu_enabled(CANCELCONFIG, value(pages, MUIA_Group_ActivePage) == 4);
}
static void menu_item(Object *menu, const char *title, const char *shortcut, int id)
{
    Object *item = MenuitemObject, MUIA_UserData, id, MUIA_Menuitem_Title, title, MUIA_Menuitem_Shortcut, shortcut,
           End;
    DoMethod(menu, OM_ADDMEMBER, item);
    if (id)
    {
        if (id <= NAV_DELETE_TASK) menu_items[id] = item;
        notify(item, MUIA_Menuitem_Trigger, MUIV_EveryTime, id);
    }
}
static Object *new_menu(Object *strip, const char *title)
{
    Object *menu = MenuObject, MUIA_Menu_Title, title, End;
    DoMethod(strip, OM_ADDMEMBER, menu);
    return menu;
}
static void iconify_workspace(void)
{
    /* MUI retains open windows and unsaved buffers while iconified. */
    set(app,MUIA_Application_Iconified,TRUE);
}
static void build_utility_menus(void)
{
    /* The application owns this strip. The main window owns its fuller strip.
     * Utility dialogs inherit only commands that cannot switch task or save
     * the wrong editor while a dialog has focus. */
    Object *menu=new_menu(utility_menus,"Workspace");
    menu_item(menu,"Iconify","H",APP_ICONIFY);
    menu=new_menu(utility_menus,"Settings");
    menu_item(menu,"MUI Settings...",NULL,MUIPREFS);
    menu=new_menu(utility_menus,"Help");
    menu_item(menu,"Contents...",NULL,HELP);
    menu_item(menu,"Keyboard shortcuts...","K",SHORTCUTS);
    menu_item(menu,NM_BARLABEL,NULL,0);
    menu_item(menu,"About...","?",ABOUT);
}
static Object *build_menus(void)
{
    Object *strip = MenustripObject, End;
    Object *menu = new_menu(strip, "Workspace");
    menu_item(menu, "New Workspace...", "N", NEWPROJECT);
    menu_item(menu, "Edit Workspace...", NULL, RENAMEPROJECT);
    menu_item(menu, "Open...", "O", IMPORTPROJECT);
    menu_item(menu, NM_BARLABEL, NULL, 0);
    menu_item(menu, "Save", "S", SAVE);
    menu_item(menu, NM_BARLABEL, NULL, 0);
    menu_item(menu,"Hide Workspace",NULL,NAV_HIDE_PROJECT);
    menu_item(menu,"Archive Workspace",NULL,NAV_ARCHIVE_PROJECT);
    menu_item(menu,"Delete Workspace...",NULL,NAV_DELETE_PROJECT);
    menu_item(menu, NM_BARLABEL, NULL, 0);
    menu_item(menu, "About...", "?", ABOUT);
    menu_item(menu, NM_BARLABEL, NULL, 0);
    menu_item(menu, "Iconify", "H", APP_ICONIFY);
    menu_item(menu, "Quit", "Q", QUIT);
    menu = new_menu(strip, "Edit");
    menu_item(menu, "Cut", "X", CUT);
    menu_item(menu, "Copy", "C", COPY);
    menu_item(menu, "Paste", "V", PASTE);
    menu_item(menu, NM_BARLABEL, NULL, 0);
    menu_item(menu, "Erase", NULL, ERASE);
    menu_item(menu, "Select All", "A", SELECTALL);
    menu_item(menu, NM_BARLABEL, NULL, 0);
    menu_item(menu, "Undo", "Z", UNDO);
    menu_item(menu, "Redo", NULL, REDO);
    menu_item(menu,"Quick Open...","/",QO_OPEN);
    menu_item(menu,"Complete identifier",NULL,ED_COMPLETE);
    menu_item(menu,"Find definition on Pi",NULL,PI_DEFINITION);
    menu_item(menu,"Find references on Pi",NULL,PI_REFERENCES);
    menu_item(menu,"C definition (clangd)",NULL,PI_C_DEFINITION);
    menu_item(menu,"Check Python on Pi",NULL,PI_CHECK_PYTHON);
    menu_item(menu,"Close file tab","W",TAB_CLOSE);
    menu_item(menu, "Find in workspace...", "F", PS_OPEN);
    menu = new_menu(strip, "Task");
    menu_item(menu, "New Task...", NULL, NEWTASK);
    menu_item(menu, "Edit Task...", NULL, RENAMETASK);
    menu_item(menu, "New child agent...", NULL, AT_CHILD);
    menu_item(menu, "Open parent task", NULL, AT_PARENT);
    menu_item(menu, "Next conversation", NULL, CHAT_NEXT);
    menu_item(menu, "Compare agents...", NULL, COMPARE_OPEN);
    menu_item(menu, "Follow-up messages...", "T", MQ_OPEN);
    menu_item(menu, "Scheduled work...", NULL, SC_OPEN);
    menu_item(menu, "Install agent instructions", NULL, INSTRUCTIONS);
    menu_item(menu, "Mark Done", NULL, MARKDONE);
    menu_item(menu,"Hide task",NULL,NAV_HIDE_TASK);
    menu_item(menu,"Archive task",NULL,NAV_ARCHIVE_TASK);
    menu_item(menu,"Delete task...",NULL,NAV_DELETE_TASK);
    menu_item(menu, NM_BARLABEL, NULL, 0);
    menu_item(menu, "Build", "B", BUILD);
    menu_item(menu, "Run", "R", RUN);
    menu_item(menu, "Start Agent", NULL, AGENT);
    menu_item(menu, "Cancel Job", NULL, CANCEL);
    menu_item(menu, NM_BARLABEL, NULL, 0);
    menu_item(menu, "Git Status", NULL, GITSTATUS);
    menu_item(menu, "Git Diff", NULL, DIFF);
    menu = new_menu(strip, "View");
    menu_item(menu, "Source preview...",NULL,PV_OPEN);
    menu_item(menu, "Toggle Workspace panel",NULL,UI_LEFT);
    menu_item(menu, "Toggle Files and CLI",NULL,UI_RIGHT);
    menu_item(menu, "Reset panel sizes",NULL,UI_RESET);
    menu_item(menu, "Refresh status",NULL,UI_METRICS);
    menu_item(menu, "Kanban board...", "Y", KB_OPEN);
    menu_item(menu, "Task queue...", "J", Q_OPEN);
    menu_item(menu, "Scratchpads...", "L", SP_OPEN);
    menu_item(menu, "Review agent edits...", "U", CR_OPEN);
    menu_item(menu, "Activity / processes...", NULL, TM_ACTIVITY_OPEN);
    menu_item(menu, "Agent", "1", PAGE_AGENT);
    menu_item(menu, "Editor", "2", PAGE_EDITOR);
    menu_item(menu, "Build log", "3", PAGE_OUTPUT);
    menu_item(menu, "Changes", "4", PAGE_CHANGES);
    menu = new_menu(strip, "Tools");
    menu_item(menu, "Repository group...", NULL, RG_OPEN);
    menu_item(menu, "Live mirror...", NULL, LM_OPEN);
    menu_item(menu, "Git branches and worktrees...", "G", GT_OPEN);
    menu_item(menu, "Pi / A314 jobs...", NULL, GT_PI);
    menu_item(menu, "A314 Network...", NULL, AN_OPEN);
    menu_item(menu, "Pi console...", NULL, PI_CONSOLE);
    menu_item(menu, "Pi Rust...", NULL, PR_OPEN);
    menu_item(menu,"Task image attachments...",NULL,IM_OPEN);
    menu_item(menu, NM_BARLABEL, NULL, 0);
    menu_item(menu, "Process Monitor...", "I", TM_ACTIVITY_OPEN);
    menu_item(menu, "Recovery...", "D", RC_OPEN);
    menu = new_menu(strip, "Settings");
    menu_item(menu,"Getting started...",NULL,SETUP_OPEN);
    menu_item(menu,"Application profiles...",NULL,AP_OPEN);
    menu_item(menu, "Preferences", ",", SETTINGS);
    menu_item(menu, "Prompts...", "P", PL_OPEN);
    menu_item(menu, "Agents / CLI / Scripts...", "E", PF_OPEN);
    menu_item(menu, "Agent access / MCP...", "M", AC_OPEN);
    menu_item(menu, "MUI Settings...", NULL, MUIPREFS);
    menu_item(menu, NM_BARLABEL, NULL, 0);
    menu_item(menu, "Save Settings", NULL, SAVECONFIG);
    menu_item(menu, "Use Settings", NULL, USECONFIG);
    menu_item(menu, "Cancel Edits", NULL, CANCELCONFIG);
    menu = new_menu(strip, "Help");
    menu_item(menu, "Contents...", NULL, HELP);
    menu_item(menu, "Keyboard shortcuts...", "K", SHORTCUTS);
    navigation_menus=menu_items;
    navigation_menu_titles();
    return strip;
}
#include "workspace_menus.h"
#ifndef TERMIC_APP_BASE
#define TERMIC_APP_BASE "TERMIC"
#endif
#ifndef TERMIC_APP_TITLE
#define TERMIC_APP_TITLE "Termic"
#endif
static void workspace_fonts(void)
{
    struct TextAttr ui={"helvetica.font",13,0,FPF_DISKFONT},code={"courier.font",13,0,FPF_DISKFONT};
    if(DiskfontBase) {
        if(!bodyfont)bodyfont=OpenDiskFont(&ui);
        if(!codefont)codefont=OpenDiskFont(&code);
    }
}
/* Only used at application startup. Do not force geometry during resize,
 * zoom, or iconification: Intuition owns those transitions. */
static int workspace_open_initial(void)
{
    set(win,MUIA_Window_Open,TRUE);
    if(!value(win,MUIA_Window_Open))return 0;
    set(win,MUIA_Window_ID,MAKE_ID('T','R','M','5'));
    return 1;
}
/* UI construction: MUI owns the object tree after successful assembly.
 * Widgets get one UI task; even the Boing Ball only needs one referee. */
static int build_ui(void)
{
    Object *body,*agent,*editpage,*buildpage,*changes,*settings,*toolbar,*processorpage,*main_strip,*permanent_bar;
    if(!*view_store.root)view_store_init(&view_store,NULL);
    if(!view_cache_registered){atexit(view_cache_cleanup);view_cache_registered=1;}
    workspace_class=__termic_mui_class(MUIMasterBase,NULL,MUIC_Group,NULL,sizeof(struct WorkspaceData),(APTR)workspace_dispatch);
    if(!workspace_class)return 0;
    workspace_fonts();
    profiles_load(&profile_live);
    utility_menus=MenustripObject,End;
    if(!utility_menus)return 0;
    app = ApplicationObject, MUIA_Application_Menustrip,utility_menus, MUIA_Application_Title, TERMIC_APP_TITLE, MUIA_Application_Base, TERMIC_APP_BASE,
    MUIA_Application_Version, version_tag + 1, MUIA_Application_SingleTask, TRUE,
    MUIA_Application_Description, "Native Amiga development workspace", End;
    if (!app)
        return 0;
    build_utility_menus();
    project_pane=VGroup,GroupFrame,InnerSpacing(2,2),MUIA_Group_Spacing,2,
        Child,label("Workspace"),
        Child,HGroup,Child,navigation_caption("Show"),Child,navigation_filter=cycle(navigation_filters),End,
        Child,navigation_view=navigation_list(),
        Child,project_actions=HGroup,MUIA_Group_Spacing,4,
        Child,compact_button("New Workspace, add task or edit selected...",WF_OPEN,AI_NEW,24),
        Child,HVSpace,End,End;
    task_actions=project_actions;task_pane=project_pane;
    notify(navigation_view,MUIA_Listview_DoubleClick,TRUE,WF_EDIT);
    set(navigation_view,MUIA_CycleChain,1);
    set(navigation_view,MUIA_ShortHelp,"Click the arrow to expand/collapse. Click [+] beside a Workspace to add its task. Double-click a name to edit details. The bottom + offers New Workspace, Add Task and Edit Selected. Show filters reveal hidden/archived items.");
    workspace_left=mui_viewport(VGroup,Child,project_pane,End);
    set(workspace_left,MUIA_Weight,panels.nav);
    file_pane=VGroup,GroupFrame,InnerSpacing(2,2),MUIA_Group_Spacing,2,
        Child,label("Files"),Child,file_view=list(&files),Child,newname=entry(180),Child,HGroup,
        Child,button("Create file",NEWFILE),Child,button("Refresh files",REFRESH),Child,HVSpace,End,End;
    cli_pane=VGroup,GroupFrame,InnerSpacing(2,2),MUIA_Group_Spacing,2,
        Child,command_mode=cycle(command_modes),
        Child,cli_directory=elastic_label("Select a Workspace or task"),Child,editor(&cli_output,1),Child,command=entry(1024),
        Child,HGroup,Child,cli_execute=button("Execute",SHELL),Child,button("Stop Shell",CLI_STOP_UI),Child,HVSpace,End,End;
    workspace_files=mui_viewport(VGroup,Child,file_pane,Child,files_balance=BalanceObject,End,Child,cli_pane,End);
    set(workspace_files,MUIA_Weight,panels.files);
    set(file_pane,MUIA_VertWeight,panels.upper);set(cli_pane,MUIA_VertWeight,panels.lower);
    cli_view_render();
    set(cli_output,MUIA_ShortHelp,"Persistent Shell: click and type commands or interactive replies. Ctrl-C or Stop interrupts this Shell. EndCLI closes it. Right-Amiga-C copies selected text.");
    set(command,MUIA_ShortHelp,"Send a line to the persistent Shell. CLI accepts Shell commands; ARexx prefixes RX; MicroPython and Pi Python 3 open a REPL with an empty field; Pi Linux opens the Pi shell. Pi files use the Pi filesystem.");
    agent=VGroup,MUIA_Group_Spacing,3,
        Child,agent_tab_bar(),
        Child,VGroup,MUIA_Weight,80,Child,activity_caption=elastic_label("Activity: Agent (cyan) / Log (amber)"),
        Child,editor(&transcript,1),End,
        Child,HGroup,Child,chat_picker=cycle(chat_choices),Child,history_find=entry(120),Child,button("Find history",HISTORYNEXT),
        Child,button("Prompts",PL_OPEN),Child,button("Shortcuts",SHORTCUTS),End,
        Child,agent_compose=VGroup,MUIA_Weight,20,
        Child,VGroup,MUIA_Weight,100,Child,instruction_caption=label("Task instructions"),Child,editor(&prompt,0),End,
        Child,profile_actions=HGroup,MUIA_Weight,0,MUIA_Group_Spacing,0,MUIA_Group_SameHeight,TRUE,
        Child,profile_picker=launcher_cycle(kinds),Child,HVSpace,
        Child,profile_fast=launcher_cycle(launcher_yolo),Child,RectangleObject,MUIA_FixWidth,2,End,
        Child,profile_buttons=HGroup,MUIA_HorizWeight,0,MUIA_Group_Spacing,2,MUIA_Group_SameSize,TRUE,
        Child,compact_button("Save task",SAVETASK,AI_SAVE,22),
        Child,compact_button("Start agent (Shift F1)",AGENT,AI_AGENT,22),
        Child,compact_button("Stop current job (Shift F10)",CANCEL,AI_STOP,22),
        Child,compact_button("New conversation",NEWSESSION,AI_PROMPT,22),End,End,End,End;
    set(chat_picker,MUIA_HorizWeight,0);
    set(chat_picker,MUIA_ShortHelp,"Independent conversations in this task. Source files and task instructions stay shared.");
    notify(chat_picker,MUIA_Cycle_Active,MUIV_EveryTime,CHAT_CHANGE);
    set(prompt,MUIA_ShortHelp,"Task instructions. Agent responses are cyan; worker logs are amber.");
    set(profile_picker,MUIA_HorizWeight,0);
    set(profile_picker,MUIA_ShortHelp,"Agent profile for this task");
    set(profile_fast,MUIA_HorizWeight,0);
    set(profile_fast,MUIA_ShortHelp,"YOLO mode for the selected agent profile");
    editpage=VGroup,MUIA_Group_Spacing,2,Child,filename=elastic_label("main.c"),Child,file_tabs(),Child,editor(&source,0),
        Child,HGroup,Child,findtext=entry(120),Child,button("Find",FIND),Child,button("Find next",FINDNEXT),End,End;
    set(findtext,MUIA_ShortHelp,"Return finds the next match and wraps to the start. Find starts at the top.");
    set(file_view,MUIA_ShortHelp,"Select a file to edit. Double-click the highlighted file to return to the editor.");
    buildpage=VGroup,Child,editor(&output,1),Child,diagnostic_view=list(&diagnostic_list),End;
    set(diagnostic_view,MUIA_Weight,20);set(output,MUIA_ShortHelp,"Build and job output. Double-click a compiler diagnostic to open its source location.");
    changes=VGroup,Child,HGroup,Child,button("Pi status",GITSTATUS),Child,button("Pi diff",DIFF),Child,button("Prepare Pi",GITINIT),End,
        Child,HGroup,Child,button("Review edits",CR_OPEN),Child,button("Branches",GT_OPEN),End,
        Child,editor(&review,1),Child,commit=entry(256),Child,button("Sync and commit on Pi",GITCOMMIT),End;
    set(commit,MUIA_ShortHelp,"Commit message. Configure Git identity in CLI first.");
    settings=VGroup,MUIA_Group_Spacing,3,
        Child,button("Agents / CLI / Scripts...",PF_OPEN),Child,button("Agent access / MCP...",AC_OPEN),
        Child,label("Default API model"),Child,model=entry(128),Child,label("API key (blank keeps saved key)"),
        Child,keyfield=StringObject,StringFrame,MUIA_String_Secret,TRUE,MUIA_String_MaxLen,512,MUIA_CycleChain,1,End,
        Child,button("Test verified HTTPS",PROBE),Child,label("Workspaces drawer (restart to apply)"),Child,projectdrawer=entry(180),
        Child,label("Build command (must produce Program.new)"),Child,buildcommand=entry(512),Child,HGroup,MUIA_Group_Spacing,6,Child,button("Save build command",SAVEBUILD),Child,HVSpace,End,
        Child,HGroup,MUIA_Group_Spacing,6,Child,button("Save preferences",SAVECONFIG),Child,button("Use",USECONFIG),Child,button("Cancel",CANCELCONFIG),Child,HVSpace,End,Child,HVSpace,End;
    processorpage=termic_monitor_page(app,monitor_fixture);
    if(!processorpage)return 0;
    workspace_tabs=MUI_NewObject("Title.mui",Child,label("Agent"),Child,tab_caption[0]=label("Editor"),
        Child,tab_caption[1]=label("Build log"),Child,tab_caption[2]=label("Changes"),
        Child,tab_caption[3]=label("Settings"),Child,tab_caption[4]=label("Processors"),TAG_DONE);
    if(!workspace_tabs)return 0;
    pages=PageGroup,Child,workspace_tabs,Child,mui_viewport(agent),Child,mui_viewport(editpage),Child,mui_viewport(buildpage),
        Child,mui_viewport(changes),Child,mui_viewport(settings),Child,mui_viewport(processorpage),End;
    workspace_center=VGroup,MUIA_Weight,panels.center,MUIA_Group_Spacing,2,Child,heading=elastic_label("Termic workspace"),Child,pages,End;
    main_strip=build_menus();
    if(!main_strip || !(permanent_bar=bar_build(main_strip)))return 0;
    toolbar=HGroup,MUIA_Group_Spacing,2,Child,permanent_bar,
        Child,workspace_extra=HGroup,MUIA_Group_Spacing,3,
            Child,bar_action(AI_LEFTPANE,"Toggle Workspace panel",UI_LEFT),
            Child,bar_action(AI_SEARCH,"Quick Open (Right Amiga /)",QO_OPEN),
            Child,editor_save=button("Save",SAVE),Child,button("Build",BUILD),Child,button("Run",RUN),
            Child,button("Cancel",CANCEL),Child,bar_action(AI_RIGHTPANE,"Toggle Files and CLI",UI_RIGHT),End,End;
    workspace_small_actions=HGroup,MUIA_Group_Spacing,2,
        Child,workspace_view=cycle(workspace_views),Child,HVSpace,
        Child,bar_action(AI_SEARCH,"Quick Open",QO_OPEN),Child,compact_save=button("Save",SAVE),Child,button("Build",BUILD),
        Child,button("Run",RUN),Child,button("Cancel",CANCEL),End;
    workspace_row=HGroup,MUIA_Group_Spacing,3,Child,workspace_left,Child,workspace_balance_a=BalanceObject,End,
        Child,workspace_center,Child,workspace_balance_b=BalanceObject,End,Child,workspace_files,End;
    workspace_body=NewObject(workspace_class->mcc_Class,NULL,MUIA_Group_Spacing,2,
        MUIA_InnerLeft,2,MUIA_InnerRight,2,MUIA_InnerTop,2,MUIA_InnerBottom,2,
        Child,toolbar,Child,workspace_small_actions,Child,workspace_row,Child,HGroup,Child,status=elastic_label("Ready"),
        Child,metrics=elastic_label(""),End,TAG_DONE);
    set(metrics,MUIA_HorizWeight,130);
    set(metrics,MUIA_ShowMe,FALSE);
    body=workspace_body;
    /* Start compact so a small screen can open the window before its first
     * layout pass. Native MUI/Intuition controls handle drag, zoom and sizing. */
    set(workspace_extra,MUIA_ShowMe,FALSE);
    set(activity_caption,MUIA_ShowMe,FALSE);set(instruction_caption,MUIA_ShowMe,FALSE);
    set(workspace_left,MUIA_ShowMe,FALSE);set(workspace_files,MUIA_ShowMe,FALSE);
    set(workspace_balance_a,MUIA_ShowMe,FALSE);set(workspace_balance_b,MUIA_ShowMe,FALSE);
    win=MUI_NewObject(MUIC_Window,MUIA_Window_Title,"Termic Amiga " TERMIC_VERSION,
        MUIA_Window_ScreenTitle,"Termic Amiga Workspace",
        /* Defer the ID until first open so saved MUI geometry cannot override
         * maximized startup. Later iconify/reopen retains the user's size. */
        MUIA_Window_LeftEdge,0,MUIA_Window_TopEdge,MUIV_Window_TopEdge_Delta(0),
        MUIA_Window_Width,MUIV_Window_Width_Visible(100),MUIA_Window_Height,MUIV_Window_Height_Visible(100),
        MUIA_Window_AltLeftEdge,MUIV_Window_AltLeftEdge_Centered,
        MUIA_Window_AltTopEdge,MUIV_Window_AltTopEdge_Centered,
        MUIA_Window_AltWidth,MUIV_Window_AltWidth_Visible(75),MUIA_Window_AltHeight,MUIV_Window_AltHeight_Visible(75),
        MUIA_Window_Menustrip,main_strip,MUIA_Window_RootObject,body,TAG_DONE);
    if (!win)
        return 0;
    DoMethod(app, OM_ADDMEMBER, win);
    termic_monitor_attach(win);
    profile_window=build_profiles_window();
    if(!profile_window) return 0;
    access_window=build_access_window();
    if(!access_window) return 0;
    if(!flow_build_windows() || !message_build_window() || !recovery_build_window() || !change_build_window() || !search_build_window() || !pad_build_window() || !git_build_window() || !a314_build() || !schedule_build_window())return 0;
    profiles_picker_refresh();
    notify(workspace_view,MUIA_Cycle_Active,MUIV_EveryTime,UI_VIEW);
    notify(pages,MUIA_Group_ActivePage,MUIV_EveryTime,UI_PAGE);
    notify(win, MUIA_Window_CloseRequest, TRUE, QUIT);
    notify(win, MUIA_Window_InputEvent, (ULONG) "-repeat help", HELP);
    notify(win, MUIA_Window_InputEvent, (ULONG) "shift help", ABOUT);
    notify(win, MUIA_Window_ActiveObject, MUIV_EveryTime, UPDATE_MENUS);
    notify(navigation, MUIA_List_Active, MUIV_EveryTime, NAV_SELECT);
    notify(navigation_filter,MUIA_Cycle_Active,MUIV_EveryTime,NAV_FILTER);
    notify(files, MUIA_List_Active, MUIV_EveryTime, FILESEL);
    {
        const char *keys[] = {"-repeat f1", "-repeat f2", "-repeat f3", "-repeat f4",
                              "-repeat f5", "-repeat f6", "-repeat f7", "-repeat f8",
                              "-repeat f9", "-repeat f10"};
        int ids[] = {PAGE_AGENT, PAGE_EDITOR, PAGE_OUTPUT, PAGE_CHANGES, PAGE_SETTINGS,
                     BUILD,      RUN,         SAVE,        NEWTASK,      QUIT};
        int i;
        for (i = 0; i < 10; i++)
            notify(win, MUIA_Window_InputEvent, (ULONG)keys[i], ids[i]);
    }
    {
        const char *keys[] = {"shift f1", "shift f2", "shift f3", "shift f4", "shift f5",
                              "shift f6", "shift f7", "shift f8", "shift f9", "shift f10"};
        int ids[] = {AGENT,     FOCUSFILE, FOCUSCOMMAND, FOCUSCOMMIT, GITINIT,
                     GITSTATUS, DIFF,      MARKDONE,     NEWPROJECT,  CANCEL};
        int i;
        for (i = 0; i < 10; i++)
            notify(win, MUIA_Window_InputEvent, (ULONG)keys[i], ids[i]);
    }
    notify(diagnostic_view,MUIA_Listview_DoubleClick,TRUE,ED_DIAGNOSTIC);
    notify(file_view,MUIA_Listview_DoubleClick,TRUE,FILESEL);
    notify(findtext,MUIA_String_Acknowledge,MUIV_EveryTime,FINDNEXT);
    notify(source,MUIA_TextEditor_ContentsChanged,TRUE,ED_CHANGED);
    notify(source,MUIA_TextEditor_HasChanged,MUIV_EveryTime,ED_STATUS);
    notify(source,MUIA_TextEditor_ReadOnly,MUIV_EveryTime,ED_STATUS);
    notify(history_find, MUIA_String_Acknowledge, MUIV_EveryTime, HISTORYNEXT);
    notify(newname, MUIA_String_Acknowledge, MUIV_EveryTime, NEWFILE);
    notify(commit, MUIA_String_Acknowledge, MUIV_EveryTime, GITCOMMIT);
    notify(command, MUIA_String_Acknowledge, MUIV_EveryTime, CLI_FIELD);
    notify(command_mode,MUIA_Cycle_Active,MUIV_EveryTime,CLI_MODE);
    restore_preferences();
    {
        Object *editors[] = {source, prompt, transcript, output, review, cli_output};
        int i;
        for (i = 0; i < 6; i++)
        {
            notify(editors[i], MUIA_TextEditor_AreaMarked, MUIV_EveryTime, UPDATE_MENUS);
            notify(editors[i], MUIA_TextEditor_UndoAvailable, MUIV_EveryTime, UPDATE_MENUS);
            notify(editors[i], MUIA_TextEditor_RedoAvailable, MUIV_EveryTime, UPDATE_MENUS);
        }
    }
    set(source, MUIA_TextEditor_ExportHook, MUIV_TextEditor_ExportHook_NoStyle);
    set(source, MUIA_TextEditor_PasteColors, FALSE);
    return 1;
}
/* Application lifetime and event dispatch. Long jobs belong to workers;
 * Workbench should not need a coffee break whenever an agent takes one. */
/* Never change the running profile. The singleton owns the Termic: assign.
 * Stage the starter before publishing it so retries cannot overwrite edits. */
static int app_prepare(void)
{
    char stage[PATH_SIZE];
    if(!APP_NAMED)return 1;
    if(!mkdir_safe(APP_PROFILES) || !mkdir_safe(APP_CONFIG) ||
       !mkdir_safe("ENV:Termic") || !mkdir_safe(APP_TEMP_ROOT) ||
       !mkdir_safe(APP_ENV) || !mkdir_safe(app_profile.projects))return 0;
    if(exists(app_profile.starter))return 1;
    join(stage,APP_CONFIG,"Starter.new");
    if(exists(stage) || !mkdir_safe(stage) || !clone_sources(template_project,stage,0))return 0;
    return Rename((STRPTR)stage,(STRPTR)app_profile.starter)!=0;
}
static int app_startup(int *argc,char ***argv)
{
    char *saved;int ok;
    if(*argc>1)return app_args(argc,argv);
    saved=read_text(APP_START_FILE,APP_ID_SIZE);
    if(!saved)return !exists(APP_START_FILE);
    saved[strcspn(saved,"\r\n")]=0;
    ok=app_select(saved);free(saved);return ok;
}
int main(int argc, char **argv)
{
    ULONG id, signals, received;
    int done = 0, result = 20, storage_failed = 0;
    BPTR root;
    char path[PATH_SIZE];
    if (argc == 5 && !strcmp(argv[1], "--a314-network")) return a314_worker(argv+2);
    if (argc == 2 && !strcmp(argv[1], "--version"))
    {
        puts(version_tag + 7);
        return 0;
    }
    if (argc == 3 && !strcmp(argv[1], "--icon"))
        return icon(argv[2]);
    /* Claim the singleton before touching the shared assign or preferences.
       A second copy must not redirect the already running workspace's files. */
    memset(&control_port, 0, sizeof(control_port));
    control_port.mp_Node.ln_Name = (STRPTR)"TermicWorkspaceUI";
    control_port.mp_Node.ln_Type = NT_MSGPORT;
    control_port.mp_Flags = PA_IGNORE;
    control_port.mp_SigTask = FindTask(NULL);
    Forbid();
    if (!FindPort((STRPTR)"TermicWorkspaceUI"))
    {
        AddPort(&control_port);
        control_registered = 1;
    }
    Permit();
    if (!control_registered)
    {
        puts("Termic is already running. Close its window before starting another copy.");
        return 20;
    }
    root = DupLock(GetProgramDir());
    if (!root)
    {
        RemPort(&control_port);
        return 20;
    }
    if (!AssignLock((STRPTR) "Termic", root))
    {
        UnLock(root);
        RemPort(&control_port);
        return 20;
    }
    IntuitionBase = (struct IntuitionBase *)OpenLibrary((STRPTR) "intuition.library", 37);
    MUIMasterBase = OpenLibrary((STRPTR) "muimaster.library", 21);
    if (!IntuitionBase || !MUIMasterBase)
        goto cleanup;
    GfxBase = (struct GfxBase *)OpenLibrary((STRPTR) "graphics.library", 37);
    AslBase = OpenLibrary((STRPTR) "asl.library", 37);
    DiskfontBase = OpenLibrary((STRPTR) "diskfont.library", 37);
    if(!app_startup(&argc,&argv) || !app_prepare()){
        puts("Profile unavailable. Check its drawer, or start with --profile default.");goto cleanup;
    }
    strcpy(project_root,APP_NAMED?app_profile.projects:termic_default_project(0));
    starter_project=APP_NAMED?app_profile.starter:termic_default_project(1);
    /* Workspace fonts retain the reference layout, with MUI role fallbacks. */
    {
        char *configured = read_preference("projects-drawer", 180);
        if (configured)
            configured[strcspn(configured, "\r\n")] = 0;
        if (configured && *configured)
        {
            unsigned i;
            int valid = 1;
            for (i = 0; configured[i]; i++)
                if (!isalnum((unsigned char)configured[i]) && !strchr(":/_-", configured[i]))
                    valid = 0;
            if (valid)
                strcpy(project_root, configured);
        }
        free(configured);
        if (!strncmp(project_root, "TMGIT:", 6) &&
            SystemTags((STRPTR) "Termic:TermicStorage", TAG_DONE))
        {
            strcpy(project_root, termic_default_project(0));
            storage_failed = 1;
        }
    }
    panels_startup(APP_FILE(last,"last-workspace"));
    monitor_fixture=argc==2 && !strcmp(argv[1],"--activity-fixture");
    if (!build_ui())
    {
        puts("MUI 5.0 and TextEditor.mcc 15.56 are required. Run TermicCheck.");
        goto cleanup;
    }
    if(APP_NAMED){
        static char title[100];
        snprintf(title,sizeof(title),"Termic Amiga %s  [%s]",TERMIC_VERSION,APP_ID);
        set(win,MUIA_Window_Title,title);
    }
    mkdir_safe(project_root);
    mkdir_safe(APP_CONFIG);
    {
        char *last = argc == 3 && !strcmp(argv[1], "--workspace")
                         ? NULL
                         : read_text(APP_FILE(last,"last-workspace"), PATH_SIZE);
        char desired[PATH_SIZE];
        const char *p = argc == 3 && !strcmp(argv[1], "--workspace") ? argv[2] : last;
        *desired = 0;
        if (p && managed_path(p) && exists(p))
            strcpy(desired, p);
        free(last);
        if (*desired)
        {
            char *sub;
            scan_projects();
            strcpy(project, desired);
            sub = strstr(project, "/Tasks/");
            if (sub)
                *sub = 0;
            scan_tasks();navigation_expand(project,1);navigation_rebuild();
            load_workspace(desired);
        } else load_projects();
    }
    timer_port = CreateMsgPort();
    if (timer_port)
        timer_io = (struct timerequest *)CreateIORequest(timer_port, sizeof(*timer_io));
    if (!timer_io || OpenDevice((STRPTR)TIMERNAME, UNIT_VBLANK, (struct IORequest *)timer_io, 0))
    {
        message("Cannot open timer.device.");
        goto cleanup;
    }
    timer_open = 1;
    if (any_jobs())
        arm_timer();
    if (storage_failed)
        message(
            "Workspace volume could not mount. Using the local Projects drawer; check TermicStorage in Shell.");
    if (!workspace_open_initial())
        goto cleanup;
    workspace_layout();
    activity_scroll_bottom(transcript);
    flow_startup();message_startup();schedule_startup();schedule_listen();
    keymap_load();
    status_refresh();
    if(monitor_fixture)workspace_select(UI_PROCESSORS);
    else setup_initial();
    while (!done)
    {
        update_menus();
        signals = 0;
        while (!done && (id = DoMethod(app, MUIM_Application_NewInput, &signals)) != 0)
        {
            int n;
            char *name;
            if(bar_event(id) || workspace_event(id) || guide_event(id))continue;
            if(id==TM_ACTIVITY_OPEN) {
                workspace_select(UI_PROCESSORS);
                continue;
            }
            if(id==5805){workspace_select(0);continue;}
            if(termic_monitor_event(id))continue;
            if(id>=AC_OPEN && id<=AC_FORGET) {access_event(id);continue;}
            if(id>=PF_OPEN && id<=PF_PRESET) {profile_event(id);continue;}
            if (shortcut_event(id) || broadcast_event(id)) continue;
            if(id>=PL_OPEN && id<=PL_INSERT) {prompts_event(id);continue;}
            if(id>=QO_OPEN && id<=QO_CLOSE){quick_event(id);continue;}
            if(id==CHAT_CHANGE || id==CHAT_NEXT){chat_change(id);continue;}
            if(id>=COMPARE_OPEN && id<=COMPARE_CLOSE){compare_event(id);continue;}
            if(id>=AT_FIRST && id<=AT_DISMISS){agent_tab_event(id);continue;}
            if(id==PI_REFRESH_SEARCH || (id>=PI_PLAN && id<=PI_MODE_CHANGE)){pi_event(id);continue;}
            if(id>=PI_DEFINITION && id<=PI_CHECK_PYTHON){pi_editor_search(id);continue;}
            if(id==ED_COMPLETE){complete_identifier();continue;}
            if(id>=TAB_FIRST && id<=TAB_CLOSE){tab_event(id);continue;}
            if(id==ED_DIAGNOSTIC) {
                int row=value(diagnostic_list,MUIA_List_Active);
                if(row>=0 && row<diagnostic_count && open_file(diagnostic_rows[row].path)) {
                    workspace_select(1);
                    set(win,MUIA_Window_ActiveObject,source);
                    SetAttrs(source,MUIA_TextEditor_CursorY,diagnostic_rows[row].line-1,MUIA_TextEditor_CursorX,diagnostic_rows[row].column,TAG_DONE);
                }
                continue;
            }
            if(id==ED_STATUS) {source_editor_status();continue;}
            if(id==ED_CHANGED) {
                set(source,MUIA_TextEditor_ContentsChanged,FALSE);
                colour_pending=1;colour_delay=1;arm_timer();continue;
            }
            if(id>=IM_OPEN && id<=IM_CLOSE){images_event(id);continue;}
            if(id>=WF_OPEN && id<=WF_CLOSE) {workspace_form_event(id);continue;}
            if(id>=AN_OPEN && id<=AN_CLOSE) {a314_event(id);continue;}
            if(id>=AP_OPEN && id<=AP_CLOSE){ap_event(id);continue;}
            if(id>=PV_OPEN && id<=PV_CLOSE){pv_event(id);continue;}
            if(id>=LM_OPEN && id<=LM_CLOSE){lm_event(id);continue;}
            if(id>=RG_OPEN && id<=RG_CANCEL){rg_event(id);continue;}
            if(id>=GT_OPEN && id<=GR_CLOSE) {git_event(id);continue;}
            if(id>=SP_OPEN && id<=SP_PREVIEW) {pad_event(id);continue;}
            if(id>=RC_OPEN && id<=RC_QUEUE) {recovery_event(id);continue;}
            if(id>=SC_OPEN && id<=SC_TASK) {schedule_event(id);continue;}
            if(id>=MQ_OPEN && id<=MQ_CLEAR) {message_event(id);continue;}
            if(id>=PS_OPEN && id<=PS_GO) {search_event(id);continue;}
            if(id>=CR_OPEN && id<=CR_COMMENT) {change_event(id);continue;}
            if(id>=KB_OPEN && id<=Q_LAST) {flow_event(id);continue;}
            switch (id)
            {
            case WINDOW_DEPTH:
            {
                struct Window *w = (struct Window *)value(win, MUIA_Window_Window);
                if (w) WindowToBack(w);
                break;
            }
            case WINDOW_ZOOM:
            {
                static LONG left, top, width, height;
                static int zoomed;
                struct Window *w = (struct Window *)value(win, MUIA_Window_Window);
                if (w)
                {
                    if (!zoomed)
                    {
                        left = w->LeftEdge; top = w->TopEdge;
                        width = w->Width; height = w->Height;
                        ChangeWindowBox(w, 0, w->WScreen->BarHeight + 1,
                            w->WScreen->Width, w->WScreen->Height - w->WScreen->BarHeight - 1);
                    }
                    else ChangeWindowBox(w, left, top, width, height);
                    zoomed = !zoomed;
                }
                break;
            }
            case UPDATE_MENUS:
                if (transcript_pending && !value(transcript, MUIA_TextEditor_AreaMarked))
                    refresh_transcript();
                update_menus();
                break;
            case HELP:
                open_help();
                break;
            case APP_ICONIFY:
                iconify_workspace();
                break;
            case MUIPREFS:
                DoMethod(app, MUIM_Application_OpenConfigWindow, 0);
                break;
            case ABOUT:
                open_about();
                break;
            case ABOUTCLOSE:
                set(about_window, MUIA_Window_Open, FALSE);
                set(win, MUIA_Window_Activate, TRUE);
                break;
            case FOCUSFILE:
                workspace_select(UI_FILES);
                set(win, MUIA_Window_ActiveObject, newname);
                break;
            case FOCUSEDITOR:
                workspace_select(1);
                set(win, MUIA_Window_ActiveObject, source);
                break;
            case FOCUSCOMMIT:
                workspace_select(3);
                set(win, MUIA_Window_ActiveObject, commit);
                break;
            case FOCUSCOMMAND:
                workspace_select(UI_CLI);
                set(win, MUIA_Window_ActiveObject, command);
                break;
            case PAGE_AGENT:
            case PAGE_EDITOR:
            case PAGE_OUTPUT:
            case PAGE_CHANGES:
            case PAGE_SETTINGS:
                set(win, MUIA_Window_ActiveObject, NULL);
                workspace_select(id - PAGE_AGENT);
                if (id == PAGE_AGENT)
                    set(win, MUIA_Window_ActiveObject, prompt);
                if (id == PAGE_EDITOR)
                    set(win, MUIA_Window_ActiveObject, source);
                if (id == PAGE_SETTINGS)
                    set(win, MUIA_Window_ActiveObject, model);
                break;
            case QUIT:
            case MUIV_Application_ReturnID_Quit:
                if (save_current() && pad_save() && cli_view_close() && access_close())
                {
                    done = 1;
                }
                break;
            case NAV_SELECT:
            case NAV_TOGGLE:
            case NAV_FILTER:
            case NAV_HIDE_PROJECT:
            case NAV_HIDE_TASK:
            case NAV_ARCHIVE_PROJECT:
            case NAV_ARCHIVE_TASK:
            case NAV_DELETE_PROJECT:
            case NAV_DELETE_TASK:
            case NAV_DELETE_CONFIRM:
            case NAV_DELETE_CANCEL:
                navigation_event(id);
                break;
            case FILESEL:
                if (loading)
                    break;
                n = value(files, MUIA_List_Active);
                if (n >= 0 && n < file_count && open_file(file_names[n]))
                {
                    workspace_select(1);
                    set(win, MUIA_Window_ActiveObject, source);
                }
                break;
            case IMPORTPROJECT:
                if (save_current() && AslBase)
                {
                    struct FileRequester *r = AllocAslRequestTags(
                        ASL_FileRequest, ASLFR_TitleText, "Import source drawer", ASLFR_DrawersOnly,
                        TRUE, TAG_DONE);
                    if (r && AslRequestTags(r, TAG_DONE))
                    {
                        char dest[PATH_SIZE], np[PATH_SIZE];
                        int i;
                        for (i = 1; i < 10000; i++)
                        {
                            snprintf(dest, sizeof(dest), "%s/import-%04d", project_root, i);
                            if (!exists(dest))
                                break;
                        }
                        if (i < 10000 && mkdir_safe(dest) && clone_sources(r->fr_Drawer, dest, 0))
                        {
                            join(np, dest, "name.txt");
                            save_text(np, "Imported Workspace", 120);
                            scan_projects();
                            strcpy(project, dest);
                            load_tasks();
                            message("Source drawer imported into an independent Workspace.");
                        }
                        else
                            message("Import failed. Check the selected drawer and disk space.");
                    }
                    if (r)
                        FreeAslRequest(r);
                }
                break;
            case NEWPROJECT:
                workspace_form_open(0,NULL);
                break;
            case NEWTASK:
                workspace_form_open(1,NULL);
                break;
            case SAVE:
                if (save_current())
                    message("Saved. Previous contents are retained in .bak files.");
                break;
            case SAVETASK:
                if (save_editor(prompt, "task.txt", 8192))
                    message("Task instructions saved.");
                break;
            case NEWFILE:
                name = (char *)value(newname, MUIA_String_Contents);
                if (!source_name(name) || strchr(name, '/'))
                {
                    message("Use .c, .h, .rs, .toml, Cargo.lock, .py, .rexx, .rx, .txt, .md, .html, .htm or .svg.");
                    break;
                }
                join(path, current, name);
                if (busy(current) || exists(path))
                {
                    message("Workspace busy or file already exists.");
                    break;
                }
                if (!save_current())break;
                if (save_text(path, "", SOURCE_LIMIT))
                {
                    refresh_files();
                    if(!open_file(name))break;
                    workspace_select(1);
                    set(win, MUIA_Window_ActiveObject, source);
                    set(newname, MUIA_String_Contents, "");
                } else message("Cannot create file. Check the name and available disk space.");
                break;
            case BUILD:
                launch("--build", 2);
                break;
            case RUN:
                launch("--run", 2);
                break;
            case AGENT:
                if (prompt_command()) break;
                if (save_editor(prompt, "task.txt", 8192) && profile_prepare_launch() &&
                    save_editor(prompt, "last-prompt.txt", 8192))
                    launch("--agent", 0);
                break;
            case CANCEL:
                if((Object *)value(win,MUIA_Window_ActiveObject)==cli_output || (Object *)value(win,MUIA_Window_ActiveObject)==command)cli_view_stop();
                else cancel();
                break;
            case FIND:
            case FINDNEXT:
                name=(char *)value(findtext,MUIA_String_Contents);
                if(!name || !*name){
                    set(win,MUIA_Window_ActiveObject,findtext);
                    message("Enter text to find in the open file.");
                }else if(id==FINDNEXT && DoMethod(source,MUIM_TextEditor_Search,name,MUIF_TextEditor_Search_Next))
                    message("Next match selected.");
                else if(DoMethod(source,MUIM_TextEditor_Search,name,MUIF_TextEditor_Search_FromTop))
                    message(id==FIND?"First match selected.":"Search wrapped to the first match.");
                else message("Text not found in the open file.");
                break;
            case NEWSESSION:
                if (!chat_locked() && chat_slot)
                {
                    int n=value(profile_picker,MUIA_Cycle_Active);
                    char sessionfile[64];
                    if(n<0 || n>=picker_count) { message("Select an agent profile first.");break; }
                    profile_session(&profile_live.items[picker_row[n]],sessionfile);
                    if(!chat_file(path,sizeof(path),current,chat_slot,sessionfile))break;
                    DeleteFile((STRPTR)path);
                    join(path,current,"cli-started");DeleteFile((STRPTR)path);
                    message("Next agent request starts a new conversation. Transcript retained.");
                }
                break;
            case SAVEBUILD:
                join(path, current, "build-command.txt");
                if (!busy(current) &&
                    save_text(path, (char *)value(buildcommand, MUIA_String_Contents), 512))
                    message("Build command saved for this workspace.");
                break;
            case REFRESH:
                refresh_files();
                break;
            case SETTINGS:
                workspace_select(4);
                set(win, MUIA_Window_ActiveObject, model);
                break;
            case SAVECONFIG:
            case USECONFIG:
                configure(id == SAVECONFIG);
                break;
            case CANCELCONFIG:
                restore_preferences();
                set(pages, MUIA_Group_ActivePage, 0);
                set(win, MUIA_Window_ActiveObject, prompt);
                message(
                    "Preference edits discarded. Saved workspace build commands are unchanged.");
                break;
            case PROBE:
                launch("--probe", 2);
                break;
            case CLI_MODE:
                cli_view_mode();break;
            case CLI_STOP_UI:
                cli_view_stop();
                break;
            case CLI_RESET:
                cli_view_render();
                break;
            case CLI_INLINE:
            case CLI_FIELD:
            case SHELL:
                cli_submit();
                break;
            case GITSTATUS:
                launch("--status", 3);
                break;
            case DIFF:
                launch("--diff", 3);
                break;
            case GITINIT:
                launch("--init", 3);
                break;
            case GITCOMMIT:
                name = (char *)value(commit, MUIA_String_Contents);
                join(path, current, "commit.txt");
                if (*name && !busy(current) && save_text(path, name, 256))
                    launch("--commit", 3);
                else
                    message("Enter a commit message and wait for running jobs.");
                break;
            case UNDO:
            case REDO:
            case CUT:
            case COPY:
            case PASTE:
            case SELECTALL:
            case ERASE:
            {
                Object *target = edit_target();
                const char *cmd = id == UNDO        ? "UNDO"
                                  : id == REDO      ? "REDO"
                                  : id == CUT       ? "CUT"
                                  : id == COPY      ? "COPY"
                                  : id == SELECTALL ? "SELECTALL"
                                  : id == ERASE     ? "DELETE"
                                                    : "PASTE";
                if(target==cli_output && id==PASTE){cli_view_paste();break;}
                if (target)
                {
                    DoMethod(target, MUIM_TextEditor_ARexxCmd, cmd);
                    /* Undo may return to the imported buffer and clear the
                     * gadget's dirty flag even after a newer version was saved. */
                    if ((id == UNDO || id == REDO) &&
                        !value(target, MUIA_TextEditor_ReadOnly))
                        set(target, MUIA_TextEditor_HasChanged, TRUE);
                }
                break;
            }
            case RENAMEPROJECT:
                workspace_form_open(2,project);
                break;
            case RENAMETASK:
                workspace_form_open(2,current);
                break;
            case MARKDONE:
                join(path, current, "state.txt");
                if (!busy(current) && save_text(path, "Done", 32))
                {
                    task_row(current);
                    message("Task marked done. Files and history are retained.");
                }
                break;
            }
            if(id==NEWTASK || id==NEWPROJECT || id==MARKDONE || id==RENAMETASK ||
               id==RENAMEPROJECT || id==IMPORTPROJECT)flow_changed();
            if (done)
                break;
        }
        if (done)
            break;
        /* Reconcile geometry after MUI processes input, including resize
         * events that return no action ID, before sleeping again. */
        workspace_layout();
        if(rg_choices)rg_layout();
        cli_view_poll();
        access_poll();
        if(cli_quitting && cli_view_close() && access_close())break;
        termic_monitor_poll();
        if (signals)
        {
            received = Wait(signals | schedule_signal() | cli_view_signals() | access_signals() | termic_monitor_signals() | SIGBREAKF_CTRL_C | SIGBREAKF_CTRL_D | TERMIC_GUI_CLOSE_SIGNAL | (1UL << timer_port->mp_SigBit));
            termic_monitor_poll();
            /* Handle MUI input before the next console batch. The poll above
             * already paints once per input round; a second pass adds churn. */
            access_poll();
            if (received & schedule_signal()) {
                schedule_handle_mail(0);
                if (schedule_port->mp_MsgList.lh_Head->ln_Succ) Signal(FindTask(NULL),schedule_signal());
            }
            if (received & SIGBREAKF_CTRL_D) {pad_external_change();refresh_mcp_tasks();flow_changed();flow_tick();}
            if (received & (SIGBREAKF_CTRL_C | TERMIC_GUI_CLOSE_SIGNAL))
            {
                if (save_current() && pad_save() && cli_view_close() && access_close())
                    done = 1;
            }
            if (timer_pending && CheckIO((struct IORequest *)timer_io))
            {
                WaitIO((struct IORequest *)timer_io);
                timer_pending = 0;
                search_tick();
                job_timer_elapsed+=timer_slice;
                if(job_timer_elapsed>=500000) {job_timer_elapsed=0;a314_poll();poll_jobs();}
                if(*an_reply || search_running() || any_jobs() || colour_pending || messages_pending() || access_busy() || schedules_pending())arm_timer();
            }
        }
    }
    if(!monitor_fixture){panels_measure();panels_save(0);}
    result = 0;
cleanup:
    schedule_disconnect();
    project_search_close(&search_state);
    if (timer_pending)
    {
        AbortIO((struct IORequest *)timer_io);
        WaitIO((struct IORequest *)timer_io);
    }
    if (timer_open)
        CloseDevice((struct IORequest *)timer_io);
    if (timer_io)
        DeleteIORequest((struct IORequest *)timer_io);
    if (timer_port)
        DeleteMsgPort(timer_port);
    termic_monitor_close();
    activity_clear(&activity);
    view_cache_cleanup();
    cli_view_cleanup();access_cleanup();
    navigation_clear();
    if (app)
        MUI_DisposeObject(app);
    navigation_free_class();
    guide_free(&guide_doc);
    cJSON_Delete(prompts_items);
    cJSON_Delete(prompts_defaults);
    dispose_input_classes();
    if(board_list_class)__termic_mui_unclass(MUIMasterBase,board_list_class);
    if(workspace_class)__termic_mui_unclass(MUIMasterBase,workspace_class);
    pv_dispose();
    if(action_icon_class)__termic_mui_unclass(MUIMasterBase,action_icon_class);
    if (codefont)
        CloseFont(codefont);
    if (bodyfont)
        CloseFont(bodyfont);
    if (DiskfontBase)
        CloseLibrary(DiskfontBase);
    if (GfxBase)
        CloseLibrary((struct Library *)GfxBase);
    if (AslBase)
        CloseLibrary(AslBase);
    if (MUIMasterBase)
        CloseLibrary(MUIMasterBase);
    if (IntuitionBase)
        CloseLibrary((struct Library *)IntuitionBase);
    /* Keep the singleton until MUI, timers and libraries are finished. A
     * deployment waiter must not replace/relaunch us during that cleanup.
     * Consume late close/refresh requests before returning to the Shell. */
    Forbid();
    if(control_registered)RemPort(&control_port);
    SetSignal(0,SIGBREAKF_CTRL_C|SIGBREAKF_CTRL_D|TERMIC_GUI_CLOSE_SIGNAL);
    Permit();
    return result;
}
