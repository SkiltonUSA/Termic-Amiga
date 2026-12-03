/* Native VBCC regression: compile both with and without TEST_GUI_BREAK.
 * The default runtime exits 20 in stdio. The GUI override must finish I/O
 * and leave Ctrl-C (and an unrelated allocated signal) for its event loop.
 * No windows or public ports are created by the failing control. */
#include <proto/exec.h>
#include <dos/dos.h>
#include <stdio.h>
#include <string.h>
#ifdef TEST_GUI_BREAK
#include "../gui_break.h"
#endif
int main(int argc,char **argv)
{
    FILE *f;int value,writing;ULONG received,other=0;BYTE signal=-1;
    if(argc!=3)return 10;
    writing=!strcmp(argv[1],"write");
    if(!writing && strcmp(argv[1],"read"))return 10;
    f=fopen(argv[2],writing?"wb":"rb");if(!f)return 10;
#ifdef TEST_GUI_BREAK
    signal=AllocSignal(-1);
    if(signal<0){fclose(f);return 10;}
    other=1UL<<signal;
#endif
    Signal(FindTask(NULL),SIGBREAKF_CTRL_C|other);
    if(writing){value=fputc('X',f);if(fflush(f))value=EOF;}
    else value=fgetc(f);
    fclose(f);
    received=SetSignal(0,SIGBREAKF_CTRL_C|other);
    if(signal>=0)FreeSignal(signal);
    /* Verify persisted bytes, independently of this runtime's fputc return
     * convention (its unbuffered path returns zero on a successful write). */
    if(writing && value!=EOF){
        f=fopen(argv[2],"rb");if(!f)return 10;
        value=fgetc(f);if(fgetc(f)!=EOF)value=EOF;fclose(f);
    }
    if(value!='X' || (received & (SIGBREAKF_CTRL_C|other))!=(SIGBREAKF_CTRL_C|other))return 10;
    puts("I/O completed; signals preserved for GUI shutdown");
    return 0;
}
