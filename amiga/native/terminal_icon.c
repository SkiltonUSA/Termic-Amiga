/* Generate the Terminal IconX project's native ColorIcon. No PNG installed. */
#include "version.h"
#include <dos/dos.h>
#include <dos/dostags.h>
#include <intuition/intuition.h>
#include <workbench/workbench.h>
#include <workbench/startup.h>
#include <workbench/icon.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/icon.h>
#include <stdio.h>
#include <string.h>
struct Library *IconBase;
const char version_tag[]=TERMIC_VERSION_TAG("Terminal");
const char stack_size[]="$STACK:262144";
#include "workbench_art.h"
/* Classic two-plane fallback accompanies the native colour images. */
static UWORD image_data[2][ICON_H*4*2];
static void fallback_artwork(unsigned state)
{
 int x,y;unsigned plane;
 for(y=0;y<ICON_H;y++)for(x=0;x<ICON_W;x++) {
  unsigned color=icon_pixels[state][y*ICON_W+x],pen;
  pen=!color?0:((color==5 || color==13 || color==15 || color==23)?2:
       (color==4 || color==10 || color==11 || color==12 || color==14 || color>=19)?3:1);
  for(plane=0;plane<2;plane++)if(pen&(1U<<plane))
   image_data[state][plane*ICON_H*4+y*4+x/16]|=(UWORD)(0x8000U>>(x%16));
 }
}
static int write_tool_icon(const char *path)
{
 struct DiskObject *d=NewDiskObject(WBPROJECT);struct Image normal,selected;
 STRPTR types[]={(STRPTR)"WINDOW=CON:40/70/820/320/Terminal - Pi Linux/CLOSE",(STRPTR)"WAIT=0",NULL};
 APTR old_render,old_select;UWORD old_flags;int ok=0;
 if(!d)return 0;
 memset(&normal,0,sizeof(normal));normal.Width=ICON_W;normal.Height=ICON_H;
 normal.Depth=2;normal.PlanePick=3;normal.ImageData=image_data[0];
 selected=normal;selected.ImageData=image_data[1];
 old_render=d->do_Gadget.GadgetRender;old_select=d->do_Gadget.SelectRender;old_flags=d->do_Gadget.Flags;
 d->do_Gadget.GadgetRender=&normal;d->do_Gadget.SelectRender=&selected;
 d->do_Gadget.Flags=(old_flags&~GFLG_GADGHIGHBITS)|GFLG_GADGIMAGE|GFLG_GADGHIMAGE;
 d->do_Gadget.Width=ICON_W;d->do_Gadget.Height=ICON_H;
 d->do_Gadget.Activation=GACT_RELVERIFY;d->do_Gadget.GadgetType=GTYP_BOOLGADGET;
 d->do_StackSize=262144;d->do_CurrentX=NO_ICON_POSITION;d->do_CurrentY=NO_ICON_POSITION;
 IconControl(d,ICONCTRLA_SetWidth,ICON_W,ICONCTRLA_SetHeight,ICON_H,
  ICONCTRLA_SetPaletteSize1,ICON_COLORS,ICONCTRLA_SetPaletteSize2,ICON_COLORS,
  ICONCTRLA_SetPalette1,icon_palette,ICONCTRLA_SetPalette2,icon_palette,
  ICONCTRLA_SetImageData1,icon_pixels[0],ICONCTRLA_SetImageData2,icon_pixels[1],
  ICONCTRLA_SetTransparentColor1,0,ICONCTRLA_SetTransparentColor2,0,
  ICONCTRLA_SetFrameless,TRUE,ICONCTRLA_SetNewIconsSupport,FALSE,TAG_DONE);
 d->do_DefaultTool=(STRPTR)"C:IconX";d->do_ToolTypes=types;
 ok=PutIconTags((STRPTR)path,d,ICONPUTA_NotifyWorkbench,TRUE,TAG_DONE);
 d->do_DefaultTool=NULL;d->do_ToolTypes=NULL;
 d->do_Gadget.GadgetRender=old_render;d->do_Gadget.SelectRender=old_select;d->do_Gadget.Flags=old_flags;
 FreeDiskObject(d);return ok;
}
static void terminal_art(unsigned state)
{
 int y;
 memset(icon_pixels[state],0,sizeof(icon_pixels[state]));
 icon_rect(state,5,9,55,39,1);icon_rect(state,3,6,55,39,3);
 icon_rect(state,4,7,53,1,state?13:5);icon_rect(state,4,8,1,36,4);
 icon_rect(state,6,10,49,31,6);icon_rect(state,6,10,49,6,state?11:10);
 icon_rect(state,9,12,3,2,5);icon_rect(state,16,12,18,1,13);
 for(y=0;y<6;y++) {
  icon_rect(state,12+y,21+y,2,2,16);
  icon_rect(state,12+y,31-y,2,2,16);
 }
 icon_rect(state,24,31,10,3,state?23:5);
 icon_rect(state,6,41,49,2,2);icon_rect(state,6,41,49,1,4);
}
int main(int argc,char **argv)
{
 int ok;
 if(argc!=2)return 20;
 IconBase=OpenLibrary("icon.library",44);if(!IconBase)return 20;
 terminal_art(0);terminal_art(1);fallback_artwork(0);fallback_artwork(1);
 ok=write_tool_icon(argv[1]);CloseLibrary(IconBase);return ok?0:20;
}
