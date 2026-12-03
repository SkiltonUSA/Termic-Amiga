/* Opt-in native timing helper. Observe only Termic's own control port.
 * "startup" signals as soon as the port appears; "window" waits for the
 * main window. "burst" also repeats the signal during save/close. */
#include <exec/ports.h>
#include <intuition/intuition.h>
#include <intuition/screens.h>
#include <proto/dos.h>
#include <proto/exec.h>
#include <proto/intuition.h>
#include <proto/layers.h>
#include <stdio.h>
#include <string.h>
#include "../gui_control.h"
struct IntuitionBase *IntuitionBase;
struct Library *LayersBase;
static int window_present(void)
{
    struct Screen *screen=LockPubScreen(NULL);struct Window *w;int found=0;
    if(!screen)return 0;
    LockLayerInfo(&screen->LayerInfo);
    for(w=screen->FirstWindow;w;w=w->NextWindow)
        if(w->ScreenTitle && !strcmp(w->ScreenTitle,"Termic Amiga Workspace")){found=1;break;}
    UnlockLayerInfo(&screen->LayerInfo);UnlockPubScreen(NULL,screen);return found;
}
int main(int argc,char **argv)
{
    struct MsgPort *port;int tick,sent=0,visible,burst,wait_window,result=20;
    if(argc!=2)return 10;
    burst=!strcmp(argv[1],"burst");wait_window=strcmp(argv[1],"startup")!=0;
    if(wait_window && !burst && strcmp(argv[1],"window"))return 10;
    IntuitionBase=(struct IntuitionBase *)OpenLibrary("intuition.library",37);
    LayersBase=OpenLibrary("layers.library",37);
    if(!IntuitionBase || !LayersBase)goto done;
    for(tick=0;tick<1500;tick++) {
        visible=!wait_window || window_present();
        Forbid();port=FindPort((STRPTR)"TermicWorkspaceUI");
        if(port && visible){Signal(port->mp_SigTask,TERMIC_GUI_CLOSE_SIGNAL);sent++;}
        Permit();
        if(sent && (!burst || !port)){result=0;break;}
        Delay(1);
    }
done:
    if(LayersBase)CloseLibrary(LayersBase);
    if(IntuitionBase)CloseLibrary((struct Library *)IntuitionBase);
    printf("Shutdown requests: %d\n",sent);return result;
}
