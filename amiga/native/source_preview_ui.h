/* Read only the active editor snapshot. Never replace the edit buffer, its
 * cursor, Undo history or the file on disk with a formatted preview. */
#include "note_preview.h"
#include "svg_preview.h"
enum {PV_OPEN=7800,PV_REFRESH,PV_CLOSE};
static Object *pv_window,*pv_pages,*pv_canvas,*pv_name,*pv_note;
static struct MUI_CustomClass *pv_class;
static struct SvgImage *pv_image;
static struct ColorMap *pv_map;
static LONG pv_pens[SV_COLOURS];
static int pv_count;
static void pv_release(void)
{
    while(pv_count){
        LONG pen=pv_pens[--pv_count];
        if(pen>=0)ReleasePen(pv_map,pen);
    }
    pv_map=NULL;
}
static void pv_paint(Object *obj)
{
    struct RastPort *rp=_rp(obj);
    struct SvgImage *im=pv_image;
    LONG w=_mwidth(obj),h=_mheight(obj),l=_mleft(obj),t=_mtop(obj);
    LONG pen=GetAPen(rp),mode=GetDrMd(rp),x,y,x0,x1,y0,y1,start,idx;
    if(!im || w<=0 || h<=0)return;
    pv_map=_screen(obj)->ViewPort.ColorMap;
    while(pv_count<im->colours){
        ULONG rgb=im->rgb[pv_count];
        pv_pens[pv_count++]=ObtainBestPen(pv_map,((rgb>>16)&255)*0x01010101UL,
            ((rgb>>8)&255)*0x01010101UL,(rgb&255)*0x01010101UL,
            OBP_Precision,PRECISION_EXACT,OBP_FailIfBad,FALSE,TAG_DONE);
    }
    SetDrMd(rp,JAM1);SetAPen(rp,_pens(obj)[MPEN_SHADOW]);
    RectFill(rp,l,t,l+w-1,t+h-1);
    if(w*im->height>h*im->width)w=h*im->width/im->height;
    else h=w*im->height/im->width;
    l+=(_mwidth(obj)-w)/2;t+=(_mheight(obj)-h)/2;
    /* Blit horizontal runs rather than issuing a graphics call per pixel. */
    for(y=0;y<im->height;y++){
        y0=t+y*h/im->height;y1=t+(y+1)*h/im->height;
        if(y0==y1)continue;
        for(x=0;x<im->width;){
            start=x;idx=im->pixels[y][x++];
            while(x<im->width && im->pixels[y][x]==idx)x++;
            x0=l+start*w/im->width;x1=l+x*w/im->width;
            if(x0==x1)continue;
            SetAPen(rp,pv_pens[idx]>=0?pv_pens[idx]:_pens(obj)[MPEN_TEXT]);
            RectFill(rp,x0,y0,x1-1,y1-1);
        }
    }
    SetAPen(rp,pen);SetDrMd(rp,mode);
}
static ULONG pv_dispatch(__reg("a0") struct IClass *cl,__reg("a2") Object *obj,__reg("a1") Msg msg)
{
    ULONG result;
    if(msg->MethodID==MUIM_Cleanup)pv_release();
    result=DoSuperMethodA(cl,obj,msg);
    if(msg->MethodID==MUIM_AskMinMax){
        struct MUI_MinMax *mm=((struct MUIP_AskMinMax *)msg)->MinMaxInfo;
        mm->MinWidth+=80;mm->MinHeight+=60;
        mm->DefWidth+=SV_WIDTH;mm->DefHeight+=SV_HEIGHT;
        mm->MaxWidth=mm->MaxHeight=MUI_MAXMAX;
    }
    if(msg->MethodID==MUIM_Draw && (((struct MUIP_Draw *)msg)->flags&MADF_DRAWOBJECT))pv_paint(obj);
    return result;
}
static int pv_build(void)
{
    if(!pv_class)pv_class=__termic_mui_class(MUIMasterBase,NULL,MUIC_Area,NULL,0,(APTR)pv_dispatch);
    if(!pv_class)return 0;
    pv_window=MUI_NewObject(MUIC_Window,MUIA_Window_Title,"Termic: Source preview",
        MUIA_Window_ID,MAKE_ID('T','P','R','V'),MUIA_Window_Width,510,MUIA_Window_Height,360,
        WindowContents,VGroup,
          Child,HGroup,Child,pv_name=elastic_label(""),
            Child,HGroup,MUIA_Weight,0,Child,button("Refresh",PV_REFRESH),End,Child,button("Close",PV_CLOSE),End,
          Child,pv_pages=VGroup,MUIA_Group_PageMode,TRUE,
            Child,editor(&pv_text,1),Child,pv_canvas=NewObject(pv_class->mcc_Class,NULL,TAG_DONE),
          End,
          Child,pv_note=elastic_label(""),
        End,TAG_DONE);
    if(!pv_window)return 0;
    DoMethod(app,OM_ADDMEMBER,pv_window);
    notify(pv_window,MUIA_Window_CloseRequest,TRUE,PV_CLOSE);
    notify(pv_window,MUIA_Window_InputEvent,(ULONG)"-repeat esc",PV_CLOSE);
    return 1;
}
static void pv_dispose(void)
{
    free(pv_image);pv_image=NULL;
    if(pv_class)__termic_mui_unclass(MUIMasterBase,pv_class);
    pv_class=NULL;
}
static void pv_event(int id)
{
    const char *ext=strrchr(opened,'.'),*note;
    struct SvgImage *image=NULL;
    char *raw,*text=NULL,caption[230];
    int svg=workspace_name_equal(ext,".svg"),md=workspace_name_equal(ext,".md");
    if(id==PV_CLOSE){
        if(pv_window){
            set(pv_window,MUIA_Window_Open,FALSE);
            set(pv_text,MUIA_TextEditor_Contents,"");
            free(pv_image);pv_image=NULL;
        }
        return;
    }
    if(!source_loaded || (!svg && !md && !workspace_name_equal(ext,".html") && !workspace_name_equal(ext,".htm"))){
        message("Open a Markdown, HTML or SVG file in the editor first.");return;
    }
    raw=(char *)DoMethod(source,MUIM_TextEditor_ExportText);
    if(!raw){message("Cannot read the active editor.");return;}
    if(svg)image=svg_preview(raw);
    else text=md?note_preview(raw):html_preview(raw);
    FreeVec(raw);
    if(!pv_window && !pv_build()){free(image);free(text);message("Cannot open Source preview.");return;}
    pv_release();free(pv_image);pv_image=image;
    snprintf(caption,sizeof(caption),"%s%s",value(source,MUIA_TextEditor_HasChanged)?"* ":"",opened);
    set(pv_name,MUIA_Text_Contents,caption);
    note=md?"Markdown snapshot":svg?"SVG snapshot  /  Static shapes":"HTML reader  /  Scripts and links off";
    if(image && image->partial)note="Partial SVG  /  Some details omitted";
    if(!image && !text)note="Preview unavailable";
    set(pv_note,MUIA_Text_Contents,note);
    set(pv_text,MUIA_TextEditor_Contents,text?text:image?"":
        "Check the 32 KiB limit and file format. SVG preview supports basic shapes and paths.");
    free(text);
    set(pv_text,MUIA_TextEditor_Prop_First,0);
    set(pv_pages,MUIA_Group_ActivePage,image?1:0);
    set(pv_window,MUIA_Window_Open,TRUE);
    if(!value(pv_window,MUIA_Window_Open)){message("Cannot show Source preview.");return;}
    if(image)__termic_redraw(MUIMasterBase,pv_canvas,MADF_DRAWOBJECT);
    set(pv_window,MUIA_Window_Activate,TRUE);
}
