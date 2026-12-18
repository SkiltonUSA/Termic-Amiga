/* Included after the GUI's message()/value() helpers. Shell output is kept
 * separate from agent logs and each workspace retains its own session. */
#include "cli_session.h"
#include <devices/inputevent.h>
#include <proto/keymap.h>
#include <proto/iffparse.h>
#define CLI_ID_FTXT MAKE_ID('F','T','X','T')
#define CLI_ID_CHRS MAKE_ID('C','H','R','S')
#define CLI_UI_SESSIONS 8
#ifndef TERMIC_CLI_EXECUTABLE
#define TERMIC_CLI_EXECUTABLE "Termic:TermicCLI"
#endif
struct Library *KeymapBase,*IFFParseBase;
static struct CliView {struct CliSession session;char queued[1024];ULONG size;char draft[1024];} cli_views[CLI_UI_SESSIONS];
static struct CliView *cli_current,*cli_displayed;
static char *cli_display_text;
static ULONG cli_display_first,cli_read_first;
static int cli_reading,cli_view_width,cli_view_height;
static int cli_display_x=-1,cli_display_y=-1,cli_follow=1;
static unsigned long cli_display_discarded;
static int cli_display_cols,cli_display_rows;
static int cli_quitting;
static int cli_pi_device_visible(const char *device,const char *program)
{
 struct DosList *list,*entry;struct Process *process=(struct Process *)FindTask(NULL);APTR old=process->pr_WindowPtr;
 BPTR command;int visible=0;
 /* Inspect the mounted device list, rather than trying to mount an absent
  * optional volume. Pi itself verifies the live picmd service when launched. */
 list=LockDosList(LDF_DEVICES|LDF_READ);
 if(list){entry=FindDosEntry(list,(STRPTR)device,LDF_DEVICES);visible=entry && entry->dol_Task;UnLockDosList(LDF_DEVICES|LDF_READ);}
 if(!visible)return 0;
 process->pr_WindowPtr=(APTR)-1;command=Lock((STRPTR)program,ACCESS_READ);process->pr_WindowPtr=old;
 if(command)UnLock(command);return command!=0;
}
static int cli_pi_visible(void){return cli_pi_device_visible("PI0","C:Pi");}
static void cli_view_mode(void)
{
 ULONG mode=value(command_mode,MUIA_Cycle_Active);int available=mode<3 || cli_pi_visible();
 set(cli_execute,MUIA_Disabled,!available);
 if(!available)message("Pi option unavailable: mount PI0: and load the TF4060 A314 tools. Select this mode again to recheck.");
 else if(mode==3)message("Full Python 3 on the visible Pi. Execute with an empty field opens its REPL; files use Pi paths.");
 else if(mode==4)message("Pi Linux through A314. Execute with an empty field opens its Shell; type exit to return to AmigaDOS.");
}
static int cli_view_at_bottom(void)
{
 ULONG first=value(cli_output,MUIA_TextEditor_Prop_First);
 ULONG visible=value(cli_output,MUIA_TextEditor_Prop_Visible);
 ULONG entries=value(cli_output,MUIA_TextEditor_Prop_Entries);
 return first>=terminal_bottom(entries,visible,value(cli_output,MUIA_TextEditor_Prop_DeltaFactor));
}
static void cli_view_patch(char *text)
{
 struct CliPatch p;char saved;const char *old=cli_display_text,*cut=old;
 struct CliTerminal *t=&cli_current->session.terminal;
 unsigned long dropped=t->discarded-cli_display_discarded,i;
 /* Ring-buffer scrolling drops old rows, it does not rewrite their survivors. */
 if(dropped && dropped<CLI_TERM_HISTORY && t->cols==cli_display_cols && t->rows==cli_display_rows){
  for(i=0;i<dropped && cut;i++){cut=strchr(cut,'\n');if(cut)cut++;}
  if(cut){
   DoMethod(cli_output,MUIM_TextEditor_MarkText,0,0,0,dropped);
   DoMethod(cli_output,MUIM_TextEditor_Replace,"",0);old=cut;
  }
 }
 if(!cli_display_patch(old,text,&p))return;
 saved=text[p.new_end];text[p.new_end]=0;
 if(p.start==p.old_end){
  SetAttrs(cli_output,MUIA_TextEditor_CursorY,p.first,MUIA_TextEditor_CursorX,0,TAG_DONE);
  DoMethod(cli_output,MUIM_TextEditor_InsertText,text+p.start,MUIV_TextEditor_InsertText_Cursor);
 }else{
  DoMethod(cli_output,MUIM_TextEditor_MarkText,0,p.first,p.column,p.last);
  DoMethod(cli_output,MUIM_TextEditor_Replace,text+p.start,0);
 }
 text[p.new_end]=saved;
}
static void cli_view_render(void)
{
 char *text;int changed,x,y,width=_mwidth(cli_output),height=_mheight(cli_output);
 if(!cli_current){
  terminal_cursor_stop(0);
  free(cli_display_text);cli_display_text=NULL;cli_displayed=NULL;
  set(cli_output,MUIA_TextEditor_Contents,"\033P[E6EDF3]Click here and type, or press Execute, to start a persistent Shell.\n");return;
 }
 /* Reading history or selecting text is not an invitation to jump to EOF.
  * Compare with our last viewport: ANSI cursor motion can also scroll up.
  * Keep the terminal model current, then catch up on input or at the bottom. */
 if(cli_displayed==cli_current && !cli_follow){
  int layout=cli_relayout || width!=cli_view_width || height!=cli_view_height;
  cli_relayout=0;
  /* TextEditor brings its cursor into view during relayout. Restore a held
   * viewport before interpreting that movement as a return to live output. */
  if(cli_reading && layout)
   set(cli_output,MUIA_TextEditor_Prop_First,cli_read_first);
  if(value(cli_output,MUIA_TextEditor_AreaMarked) ||
     ((!layout || cli_reading) && value(cli_output,MUIA_TextEditor_Prop_First)!=cli_display_first && !cli_view_at_bottom())){
   cli_reading=1;cli_read_first=value(cli_output,MUIA_TextEditor_Prop_First);
   cli_view_width=width;cli_view_height=height;return;
  }
 }
 text=cli_terminal_display(&cli_current->session.terminal);if(!text)return;
 x=cli_current->session.terminal.x;
 y=cli_current->session.terminal.history_count+cli_current->session.terminal.y;
 changed=cli_displayed!=cli_current || !cli_display_text || strcmp(text,cli_display_text);
 if(changed || x!=cli_display_x || y!=cli_display_y || cli_follow){
  terminal_cursor_stop(1);
  /* Contents and cursor used to paint separately, flashing the empty/top
   * frame before scrolling back. Commit them as one TextEditor update. */
  set(cli_output,MUIA_TextEditor_Quiet,TRUE);
  if(changed){
   if(cli_displayed==cli_current && cli_display_text)cli_view_patch(text);
   else set(cli_output,MUIA_TextEditor_Contents,text);
  }
  SetAttrs(cli_output,MUIA_TextEditor_CursorY,y,MUIA_TextEditor_CursorX,x,TAG_DONE);
  set(cli_output,MUIA_TextEditor_Quiet,FALSE);
 }
 free(cli_display_text);cli_display_text=text;cli_displayed=cli_current;
 cli_display_x=x;cli_display_y=y;cli_follow=0;
 cli_display_discarded=cli_current->session.terminal.discarded;
 cli_display_cols=cli_current->session.terminal.cols;cli_display_rows=cli_current->session.terminal.rows;
 cli_display_first=value(cli_output,MUIA_TextEditor_Prop_First);
 cli_relayout=0;cli_reading=0;cli_view_width=width;cli_view_height=height;
 cli_current->session.dirty=0;
}
static void cli_view_select(const char *path)
{
 int i;
 if(cli_current)snprintf(cli_current->draft,sizeof(cli_current->draft),"%s",(char *)value(command,MUIA_String_Contents));
 cli_current=NULL;cli_follow=1;
 for(i=0;i<CLI_UI_SESSIONS;i++)if(cli_views[i].session.port && !strcmp(cli_views[i].session.directory,path)){cli_current=&cli_views[i];break;}
 set(command,MUIA_String_Contents,cli_current?cli_current->draft:"");cli_view_render();
}
static int cli_view_start(void)
{
 int i;
 if(cli_quitting)return 0;
 if(cli_current && !cli_current->session.exited)return 1;
 if(!*current){message("Select a Workspace or task before opening a Shell.");return 0;}
 if(cli_current){if(!cli_session_dispose(&cli_current->session))return 0;memset(cli_current,0,sizeof(*cli_current));}
 else for(i=0;i<CLI_UI_SESSIONS;i++)if(!cli_views[i].session.port || (cli_views[i].session.exited && !cli_views[i].session.pending)){cli_session_dispose(&cli_views[i].session);memset(&cli_views[i],0,sizeof(cli_views[i]));cli_current=&cli_views[i];break;}
 if(!cli_current){message("Eight Shell sessions are open. EndCLI closes one so another can be started.");return 0;}
 if(!cli_session_start(&cli_current->session,TERMIC_CLI_EXECUTABLE,current)){cli_current=NULL;message("Cannot start TermicCLI. Check the installed helper and Workspace directory.");return 0;}
 cli_follow=1;cli_view_render();return 1;
}
static int cli_view_input(const char *data,ULONG size)
{
 if(!cli_view_start())return 0;
 cli_follow=1;cli_current->session.dirty=1;
 if(!(cli_current->session.flags&CLI_READY)){
  if(size>sizeof(cli_current->queued)-cli_current->size){message("Shell input queue is full; wait for the program.");return 0;}
  memcpy(cli_current->queued+cli_current->size,data,size);cli_current->size+=size;return 1;
 }
 if(cli_current->size || !cli_session_send(&cli_current->session,CLI_INPUT,data,size,0,0)){message("Shell is busy receiving input; try again.");return 0;}
 return 1;
}
static int cli_paste_iff(struct IFFHandle *iff)
{
 struct ContextNode *chunk;char bytes[TERMIC_CLI_CHUNK];LONG result,total=0,size;
 if(StopChunk(iff,CLI_ID_FTXT,CLI_ID_CHRS))return 0;
 while((result=ParseIFF(iff,IFFPARSE_SCAN))==0){
  chunk=CurrentChunk(iff);if(!chunk || chunk->cn_ID!=CLI_ID_CHRS)continue;size=chunk->cn_Size;
  if(size<0 || size>(LONG)sizeof(bytes)-total || ReadChunkBytes(iff,bytes+total,size)!=size)return 0;
  total+=size;
 }
 return result==IFFERR_EOF && total && cli_view_input(bytes,total);
}
static void cli_view_paste(void)
{
 struct IFFHandle *iff=NULL;struct ClipboardHandle *clip=NULL;int opened=0,valid=0;
 IFFParseBase=OpenLibrary("iffparse.library",37);
 if(!IFFParseBase){message("Cannot read the clipboard without iffparse.library.");return;}
 iff=AllocIFF();clip=OpenClipboard(0);
 if(!iff || !clip)goto finish;
 iff->iff_Stream=(ULONG)clip;InitIFFasClip(iff);
 if(OpenIFF(iff,IFFF_READ))goto finish;opened=1;valid=cli_paste_iff(iff);
finish:
 if(opened)CloseIFF(iff);if(clip)CloseClipboard(clip);if(iff)FreeIFF(iff);
 CloseLibrary(IFFParseBase);IFFParseBase=NULL;
 if(!valid)message("Clipboard is empty, unreadable or exceeds the 1024-byte Shell input limit. Nothing was sent.");
}
static void cli_view_stop(void)
{
 if(cli_current && !cli_current->session.exited){
  cli_current->size=0;
  if(cli_session_send(&cli_current->session,CLI_STOP,NULL,0,0,0))message("Interrupt sent to this Shell. Programs must handle Ctrl-C to stop safely.");
 }else message("No running Shell in this workspace.");
}
static ULONG cli_view_keys(struct IntuiMessage *im)
{
 struct InputEvent event;char bytes[32];LONG length;
 if(!win || !cli_output || im->Code>=0x80 ||
    im->IDCMPWindow!=(struct Window *)value(win,MUIA_Window_Window) ||
    (Object *)value(win,MUIA_Window_ActiveObject)!=cli_output ||
    (im->Qualifier&(IEQUALIFIER_LCOMMAND|IEQUALIFIER_RCOMMAND)))return 0;
 if(im->Code==0x33 && (im->Qualifier&IEQUALIFIER_CONTROL)){cli_view_stop();return 1;}
 if(!KeymapBase)KeymapBase=OpenLibrary("keymap.library",37);
 if(!KeymapBase){message("Cannot open keymap.library for Shell input.");return 1;}
 memset(&event,0,sizeof(event));event.ie_Class=IECLASS_RAWKEY;event.ie_Code=im->Code;event.ie_Qualifier=im->Qualifier;
 if(im->IAddress)event.ie_EventAddress=*(APTR *)im->IAddress;
 length=MapRawKey(&event,bytes,sizeof(bytes),NULL);
 if(length>0)cli_view_input(bytes,(ULONG)length);
 return 1;
}
static ULONG cli_view_signals(void)
{int i;ULONG bits=0;for(i=0;i<CLI_UI_SESSIONS;i++)bits|=cli_session_signals(&cli_views[i].session);return bits;}
static int cli_pane_visible(void);
static void cli_cursor_sync(void);
static void cli_view_poll(void)
{
 int i,cols,rows;struct CliView *v;
 for(i=0;i<CLI_UI_SESSIONS;i++){
  v=&cli_views[i];if(!v->session.port)continue;
  cli_session_poll(&v->session);
  if(v->size && (v->session.flags&CLI_READY) && !v->session.exited && cli_session_send(&v->session,CLI_INPUT,v->queued,v->size,0,0))v->size=0;
  if(v->session.error && v==cli_current){
   ULONG j,n=v->session.rejected_size;int printable=1;
   if(n && v->session.rejected[n-1]=='\n')n--;
   for(j=0;j<n;j++)if((unsigned char)v->session.rejected[j]<32)printable=0;
   if(n && printable && !*(char *)value(command,MUIA_String_Contents)){
    v->session.rejected[n]=0;set(command,MUIA_String_Contents,v->session.rejected);
   }
   message("Shell rejected input or could not start. Rejected command text is kept when possible; check the console.");
   v->session.rejected_size=0;v->session.error=0;
  }
  if(cli_quitting && !v->session.closing && !v->session.exited)cli_session_send(&v->session,CLI_CLOSE,NULL,0,0,0);
 }
 /* Drain every Shell above, even while iconified. Only the visible terminal
  * needs a layout and paint, once per batch including any resize. */
 if(!cli_current || !cli_pane_visible()){cli_cursor_sync();return;}
 cols=(_mwidth(cli_output)-8)/(codefont?codefont->tf_XSize:8);rows=(_mheight(cli_output)-8)/(codefont?codefont->tf_YSize:8);
 if(cols<1)cols=1;if(cols>240)cols=240;if(rows<1)rows=1;if(rows>120)rows=120;
 if(cols!=cli_current->session.terminal.cols || rows!=cli_current->session.terminal.rows){
  if(cli_session_send(&cli_current->session,CLI_RESIZE,NULL,0,cols,rows) && cli_terminal_resize(&cli_current->session.terminal,cols,rows)){
   cli_current->session.dirty=1;
  }
 }
 /* On return from a compact tab, TextEditor can move First to reveal its
  * own cursor. Only a scroll in the visible pane should pause live output. */
 if(cli_current->session.dirty || cli_relayout)cli_view_render();
 else if(!cli_reading && value(cli_output,MUIA_TextEditor_Prop_First)!=cli_display_first &&
         !cli_view_at_bottom() && _mwidth(cli_output)==cli_view_width && _mheight(cli_output)==cli_view_height){
  cli_reading=1;cli_read_first=value(cli_output,MUIA_TextEditor_Prop_First);
 }
 else if(cli_reading && !value(cli_output,MUIA_TextEditor_AreaMarked) && cli_view_at_bottom())cli_reading=0;
 cli_cursor_sync();
}
static int cli_view_close(void)
{
 int i,ready=1;cli_quitting=1;cli_view_poll();
 for(i=0;i<CLI_UI_SESSIONS;i++)if(cli_views[i].session.port && (!cli_views[i].session.exited || cli_views[i].session.pending))ready=0;
 if(!ready)message("Closing Shell sessions. Waiting for programs to release their console safely.");
 return ready;
}
static void cli_view_cleanup(void)
{
 int i;for(i=0;i<CLI_UI_SESSIONS;i++)cli_session_dispose(&cli_views[i].session);
 free(cli_display_text);cli_display_text=NULL;cli_displayed=NULL;
 if(KeymapBase){CloseLibrary(KeymapBase);KeymapBase=NULL;}
}

static void cli_cursor_sync(void)
{
 struct TerminalCaret *c=&terminal_cursor;
 struct CliTerminal *t;
 int x=0,y=1;
 if(!c->shown || !*current || cli_quitting ||
    (Object *)value(win,MUIA_Window_ActiveObject)!=cli_output || !cli_pane_visible() ||
    !(_window(cli_output)->Flags&WFLG_WINDOWACTIVE) ||
    value(cli_output,MUIA_TextEditor_AreaMarked) ||
    (cli_current && (cli_reading || cli_current->session.exited || cli_current->session.closing ||
       /* Pi's raw terminal can poll instead of leaving a DOS Read pending. */
       !(cli_current->session.flags&(CLI_WAITING|CLI_RAW)) || cli_current->session.dirty ||
       value(cli_output,MUIA_TextEditor_Prop_First)!=cli_display_first))){
  terminal_cursor_stop(1);return;
 }
 if(cli_current){x=cli_display_x;y=cli_display_y;}
 if(c->blink.running && c->col==x && c->line==y)return;
 terminal_cursor_stop(1);
 c->col=x;c->line=y;c->blank=1;c->first=value(cli_output,MUIA_TextEditor_Prop_First);
 if(cli_current){
  t=&cli_current->session.terminal;
  c->blank=t->cells[t->y*t->cols+t->x].ch==' ';
 }
 caret_timer(cli_output,&c->blink,1);
 terminal_cursor_redraw(cli_output);
}
