/* Termic only. Never write the user's shared MUI preferences. */
#include "input_cursor.h"
#ifndef MUIM_GoActive
#define MUIM_GoActive   0x8042491aUL
#define MUIM_GoInactive 0x80422c0cUL
#endif
#define MUIM_Termic_Blink (TAG_USER+0x54e002)
#define CARET_MS 500
/* TextEditor.mcp configuration IDs. BlinkSpeed is in 25 ms units. */
#define TERMIC_TE_BLINK 0xad000052UL
#define TERMIC_TE_CURSOR_COLOR 0xad000054UL
static const LONG caret_speed=CARET_MS/25,caret_off=0;
static const char caret_cyan[]="r88888888,DDDDDDDD,FFFFFFFF";

static struct MUI_CustomClass *entry_class;
struct InputCaret {
    struct MUI_InputHandlerNode timer;
    int running,lit;
};
static void __termic_redraw(__reg("a6") struct Library *,__reg("a0") Object *,
                            __reg("d0") ULONG)="\tjsr\t-102(a6)";

static void caret_timer(Object *obj,struct InputCaret *c,int enable)
{
    if(c->running==enable)return;
    if(enable){
        memset(&c->timer,0,sizeof(c->timer));
        c->timer.ihn_Object=obj;
        c->timer.ihn_Method=MUIM_Termic_Blink;
        c->timer.ihn_Millis=CARET_MS;
        c->timer.ihn_Flags=MUIIHNF_TIMER;
        DoMethod(_app(obj),MUIM_Application_AddInputHandler,&c->timer);
    }else DoMethod(_app(obj),MUIM_Application_RemInputHandler,&c->timer);
    c->running=c->lit=enable;
}
static void caret_draw(Object *obj,int x,int y,int width,ULONG pen)
{
    struct RastPort *rp=_rp(obj);
    ULONG old=GetAPen(rp),mode=GetDrMd(rp);
    SetDrMd(rp,JAM1);SetAPen(rp,pen);
    RectFill(rp,x,y,x+width-1,y+1);
    SetAPen(rp,old);SetDrMd(rp,mode);
}
/* Keep String.mui's editing, keyboard navigation and native selection.
 * Measure just the visible prefix, since the form font is proportional. */
static void entry_caret(Object *obj)
{
    const char *text=(const char *)value(obj,MUIA_String_Contents);
    ULONG first=value(obj,MUIA_String_DisplayPos),pos=value(obj,MUIA_String_BufferPos);
    struct RastPort rp=*_rp(obj);
    int x,width;
    if(!text || pos<first || pos>strlen(text) || _mheight(obj)<2)return;
    SetFont(&rp,_font(obj));
    x=_mleft(obj)+TextLength(&rp,(STRPTR)(text+first),pos-first);
    width=_mright(obj)-x+1;
    if(width>0)caret_draw(obj,x,_mbottom(obj)-1,width>6?6:width,_pens(obj)[MPEN_TEXT]);
}
static ULONG entry_dispatch(__reg("a0") struct IClass *cl,__reg("a2") Object *obj,
                            __reg("a1") Msg msg)
{
    struct InputCaret *c;
    ULONG result;
    if(msg->MethodID==OM_NEW){
        obj=(Object *)DoSuperMethodA(cl,obj,msg);
        if(obj)memset(INST_DATA(cl,obj),0,sizeof(*c));
        return (ULONG)obj;
    }
    c=INST_DATA(cl,obj);
    switch(msg->MethodID){
    case MUIM_Termic_Blink:
        if(c->running){
            c->lit=!c->lit;
            __termic_redraw(MUIMasterBase,obj,MADF_DRAWOBJECT);
        }
        return 0;
    case MUIM_GoInactive:case MUIM_Hide:case MUIM_Cleanup:
        caret_timer(obj,c,0);break;
    }
    result=DoSuperMethodA(cl,obj,msg);
    if(msg->MethodID==MUIM_GoActive ||
       (msg->MethodID==MUIM_Show && result && (Object *)value(_win(obj),MUIA_Window_ActiveObject)==obj))
        caret_timer(obj,c,1);
    if(msg->MethodID==MUIM_Draw && c->lit && (_window(obj)->Flags&WFLG_WINDOWACTIVE) && !value(obj,MUIA_Disabled))
        entry_caret(obj);
    return result;
}

/* The terminal remains read-only. Paint the underline independently of the
 * scrollback, even when the Shell leaves its cursor beyond trailing spaces. */
struct TerminalCaret {
    struct InputCaret blink;
    int shown,col,line,blank,erase;
    ULONG first;
};
static struct TerminalCaret terminal_cursor;
static int cli_relayout;

static void terminal_cursor_paint(Object *obj)
{
    struct TerminalCaret *c=&terminal_cursor;
    int x,y,cw,ch;
    if(!c->blink.lit && !c->erase)return;
    if(c->first!=value(obj,MUIA_TextEditor_Prop_First) || value(obj,MUIA_TextEditor_AreaMarked))return;
    cw=_font(obj)->tf_XSize;
    ch=value(obj,MUIA_TextEditor_Prop_DeltaFactor);
    if(!terminal_caret(c->col,c->line,cw,ch,c->first,
                       _mwidth(obj),_mheight(obj),&x,&y))return;
    x+=_mleft(obj);y+=_mtop(obj);
    if(c->erase)DoMethod(obj,MUIM_DrawBackground,x,y,cw,2,x,y,0);
    else caret_draw(obj,x,y,cw,_pens(obj)[light_editor?MPEN_TEXT:MPEN_SHINE]);
}
static void terminal_cursor_redraw(Object *obj)
{
    struct TerminalCaret *c=&terminal_cursor;
    /* In the usual case the cell is blank. Only ask TextEditor to restore
     * actual glyphs when navigating back into an existing command. */
    c->erase=!c->blink.lit && c->blank && !value(obj,MUIA_TextEditor_AreaMarked)
             && c->first==value(obj,MUIA_TextEditor_Prop_First);
    __termic_redraw(MUIMasterBase,obj,c->blink.lit || c->erase?MADF_DRAWUPDATE:MADF_DRAWOBJECT);
    c->erase=0;
}
static void terminal_cursor_stop(int repaint)
{
    struct TerminalCaret *c=&terminal_cursor;
    int lit=c->blink.lit;
    caret_timer(cli_output,&c->blink,0);
    if(lit && repaint && c->shown)terminal_cursor_redraw(cli_output);
}
