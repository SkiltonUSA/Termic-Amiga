/* End-to-end MUI CLI fixture: real Shells, isolated drawers, synthetic text. */
static char fixture_worker[384];
#define TERMIC_CLI_EXECUTABLE fixture_worker
#define TERMIC_APP_BASE "TERMICCLICHECK"
#define TERMIC_APP_TITLE "Termic CLI acceptance"
#define main termic_workspace_main
#include "../gui.c"
#undef main
static int failed;
#define CHECK(x) do{if(!(x)){if(!failed)failed=__LINE__;goto finish;}}while(0)
static void pump_cli(void)
{
 ULONG signals,id;
 while((id=DoMethod(app,MUIM_Application_NewInput,&signals))!=0){workspace_event(id);termic_monitor_event(id);if(id==CLI_MODE)cli_view_mode();}
 workspace_layout();cli_view_poll();Delay(2);
}
/* Check actual MUI pixels, not just the requested timer state. Limit
 * sampling to the empty input position in this synthetic test window. */
static unsigned long input_sample(Object *o)
{
 unsigned long h=0;int x,y;
 for(y=0;y<18 && y<_mheight(o);y++)
  for(x=0;x<16 && x<_mwidth(o);x++)
   h=h*33+ReadPixel(_rp(o),_mleft(o)+x,_mtop(o)+y);
 return h;
}
static int input_blinks(Object *o)
{
 int i;unsigned long before;
 for(i=0;i<4;i++)pump_cli();
 before=input_sample(o);
 for(i=0;i<60;i++){pump_cli();if(input_sample(o)!=before)return 1;}
 return 0;
}
static int contains(const char *text,int ticks)
{
 int i,found;char *display;
 for(i=0;i<ticks;i++){
  pump_cli();display=cli_current?cli_terminal_display(&cli_current->session.terminal):NULL;
  found=display && strstr(display,text);free(display);if(found)return 1;
 }
 return 0;
}
static void line(const char *text)
{set(command,MUIA_String_Contents,text);cli_submit();}
/* Exercise the exact paste parser using a private FTXT file. The user's
 * clipboard.device unit zero is never read or overwritten by this fixture. */
static int paste_fixture(const char *text)
{
 struct IFFHandle *iff;BPTR file;char path[512];ULONG ids[5],size=strlen(text);int result=0;
 snprintf(path,sizeof(path),"%s/paste.iff",project_root);file=Open(path,MODE_NEWFILE);if(!file)return 0;
 ids[0]=MAKE_ID('F','O','R','M');ids[1]=12+size+(size&1);ids[2]=CLI_ID_FTXT;ids[3]=CLI_ID_CHRS;ids[4]=size;
 Write(file,ids,sizeof(ids));Write(file,(APTR)text,size);if(size&1)Write(file,"",1);Close(file);
 IFFParseBase=OpenLibrary("iffparse.library",37);if(!IFFParseBase)return 0;
 iff=AllocIFF();file=Open(path,MODE_OLDFILE);
 if(iff && file){iff->iff_Stream=file;InitIFFasDOS(iff);if(!OpenIFF(iff,IFFF_READ)){result=cli_paste_iff(iff);CloseIFF(iff);}}
 if(file)Close(file);if(iff)FreeIFF(iff);CloseLibrary(IFFParseBase);IFFParseBase=NULL;DeleteFile(path);return result;
}
/* Regression checks exercise real TextEditor selection/scroll attributes and
 * native message ports; no framebuffer timing thresholds or user clipboard. */
static int check_failed(int line){failed=line;return 0;}
static int cli_refresh_checks(void)
{
 struct CliSession s;struct MsgPort *reply;struct CliMessage *m;
 struct Message *message;ULONG first,signals;int i,returned=0,ports_ok=0;char line_text[64],*before,*after;
 memset(&s,0,sizeof(s));
 s.port=CreateMsgPort();reply=CreateMsgPort();
 if(!s.port || !reply || !cli_terminal_init(&s.terminal,80,25))goto ports_done;
 for(i=0;i<40;i++){
  m=AllocVec(sizeof(*m),MEMF_PUBLIC|MEMF_CLEAR);if(!m)goto ports_done;
  m->message.mn_Length=sizeof(*m);m->message.mn_ReplyPort=reply;
  m->magic=TERMIC_CLI_MAGIC;m->version=TERMIC_CLI_PROTOCOL;m->kind=CLI_STATE;
  PutMsg(s.port,&m->message);
 }
 SetSignal(0,1UL<<s.port->mp_SigBit);cli_session_poll(&s);
 signals=SetSignal(0,0);
 while((message=GetMsg(reply))){FreeVec(message);returned++;}
 if(s.dirty || returned!=16 || !(signals&(1UL<<s.port->mp_SigBit)))goto ports_done;
 while(returned<40){cli_session_poll(&s);while((message=GetMsg(reply))){FreeVec(message);returned++;}}
 ports_ok=!s.dirty;
ports_done:
 if(s.port){while((message=GetMsg(s.port)))FreeVec(message);SetSignal(0,1UL<<s.port->mp_SigBit);DeleteMsgPort(s.port);}
 if(reply){while((message=GetMsg(reply)))FreeVec(message);DeleteMsgPort(reply);}
 cli_terminal_free(&s.terminal);if(!ports_ok)return check_failed(__LINE__);
 for(i=0;i<70;i++){
  snprintf(line_text,sizeof(line_text),"History %02d\n",i);
  cli_terminal_feed(&cli_current->session.terminal,(unsigned char *)line_text,strlen(line_text));
 }
 cli_follow=1;cli_view_render();pump_cli();
 set(cli_output,MUIA_TextEditor_Prop_First,0);pump_cli();
 first=value(cli_output,MUIA_TextEditor_Prop_First);
 before=(char *)DoMethod(cli_output,MUIM_TextEditor_ExportText);if(!before)return check_failed(__LINE__);
 cli_terminal_feed(&cli_current->session.terminal,(unsigned char *)"\rHELDOUT\n",9);
 cli_current->session.dirty=1;cli_view_poll();
 after=(char *)DoMethod(cli_output,MUIM_TextEditor_ExportText);
 i=after && !strcmp(before,after) && value(cli_output,MUIA_TextEditor_Prop_First)==first && cli_current->session.dirty;
 FreeVec(before);if(after)FreeVec(after);if(!i)return check_failed(__LINE__);
 ChangeWindowBox((struct Window *)value(win,MUIA_Window_Window),0,30,800,600);
 for(i=0;i<5;i++)pump_cli();
 if(!cli_current->session.dirty)return check_failed(__LINE__);
 /* Five lines down is still inside history, even though Prop_First now
  * exceeds the number of hidden rows. It reports pixels. */
 set(cli_output,MUIA_TextEditor_Prop_First,5*value(cli_output,MUIA_TextEditor_Prop_DeltaFactor));
 cli_view_poll();if(!cli_current->session.dirty)return check_failed(__LINE__);
 set(cli_output,MUIA_TextEditor_Prop_First,terminal_bottom(value(cli_output,MUIA_TextEditor_Prop_Entries),
  value(cli_output,MUIA_TextEditor_Prop_Visible),value(cli_output,MUIA_TextEditor_Prop_DeltaFactor)));
 cli_view_poll();pump_cli();
 after=(char *)DoMethod(cli_output,MUIM_TextEditor_ExportText);
 i=after && strstr(after,"HELDOUT") && !cli_current->session.dirty && !value(cli_output,MUIA_TextEditor_Quiet);
 if(after)FreeVec(after);if(!i)return check_failed(__LINE__);
 DoMethod(cli_output,MUIM_TextEditor_MarkText,0,0,0,MUIV_TextEditor_MarkText_All);
 if(!value(cli_output,MUIA_TextEditor_AreaMarked))return check_failed(__LINE__);
 cli_terminal_feed(&cli_current->session.terminal,(unsigned char *)"SELECTION_HELD\n",15);
 cli_current->session.dirty=1;cli_view_poll();
 if(!value(cli_output,MUIA_TextEditor_AreaMarked) || !cli_current->session.dirty)return check_failed(__LINE__);
 /* Explicit typing resumes following output; raw input remains the Shell's. */
 cli_follow=1;cli_view_render();pump_cli();
 /* A program moving its cursor up is not the user scrolling into history. */
 cli_terminal_feed(&cli_current->session.terminal,(unsigned char *)"\033[H",3);
 cli_current->session.dirty=1;cli_view_poll();
 cli_terminal_feed(&cli_current->session.terminal,(unsigned char *)"HOME_OK",7);
 cli_current->session.dirty=1;cli_view_poll();
 after=(char *)DoMethod(cli_output,MUIM_TextEditor_ExportText);
 i=after && strstr(after,"HOME_OK");if(after)FreeVec(after);if(!i)return check_failed(__LINE__);
 return !cli_current->session.dirty && !value(cli_output,MUIA_TextEditor_Quiet);
}
static int menu_refresh_checks(void)
{
 char path[PATH_SIZE],saved[PATH_SIZE];struct DateStamp start,end;LONG disk_ticks,memory_ticks;int i;
 strcpy(saved,current);
 join(path,current,".mcp-lock");if(!mkdir_safe(path))return check_failed(__LINE__);
 update_menus();
 /* Menu availability is advisory. The write guard still sees external locks. */
 if(!value(menu_items[SAVE],MUIA_Menuitem_Enabled) || !busy(current))return check_failed(__LINE__);
 if(save_editor(source,"guarded.c",128))return check_failed(__LINE__);
 if(!DeleteFile(path))return check_failed(__LINE__);
 strcpy(jobs[0].path,current);jobs[0].active=1;update_menus();
 if(value(menu_items[SAVE],MUIA_Menuitem_Enabled) || !value(menu_items[CANCEL],MUIA_Menuitem_Enabled))return check_failed(__LINE__);
 jobs[0].active=0;update_menus();if(!value(menu_items[SAVE],MUIA_Menuitem_Enabled))return check_failed(__LINE__);
 DateStamp(&start);for(i=0;i<200;i++)busy(current);DateStamp(&end);
 disk_ticks=((end.ds_Days-start.ds_Days)*1440+end.ds_Minute-start.ds_Minute)*60*TICKS_PER_SECOND+end.ds_Tick-start.ds_Tick;
 DateStamp(&start);for(i=0;i<200;i++)menu_running();DateStamp(&end);
 memory_ticks=((end.ds_Days-start.ds_Days)*1440+end.ds_Minute-start.ds_Minute)*60*TICKS_PER_SECOND+end.ds_Tick-start.ds_Tick;
 snprintf(path,sizeof(path),"200 menu checks: old disk=%ld ticks; new memory=%ld ticks; Hz=%d\n",disk_ticks,memory_ticks,TICKS_PER_SECOND);
 {char report[PATH_SIZE];join(report,current,"menu-timing.txt");if(!save_text(report,path,PATH_SIZE))return check_failed(__LINE__);}
 return !strcmp(saved,current);
}
static int cli_matches_model(void)
{
 char *styled=cli_terminal_display(&cli_current->session.terminal),*plain,*shown,*w,*p;size_t n,m;int ok;
 if(!styled)return 0;plain=malloc(strlen(styled)+1);if(!plain){free(styled);return 0;}
 for(p=styled,w=plain;*p;){if(*p==27){while(*p && *p!=']')p++;if(*p)p++;}else *w++=*p++;}*w=0;
 shown=(char *)DoMethod(cli_output,MUIM_TextEditor_ExportText);
 n=strlen(plain);while(n && plain[n-1]=='\n')plain[--n]=0;
 m=shown?strlen(shown):0;while(m && shown[m-1]=='\n')shown[--m]=0;
 ok=shown && !strcmp(plain,shown);if(shown)FreeVec(shown);free(plain);free(styled);return ok;
}
static int cli_patch_checks(void)
{
 const char *cases[]={"\033[2J\033[H","word","\rX","\033[31mRED\033[0m\n",
  "\033[H\033[K","\033[2;1Hrow2","\033[3J\033[2J\033[H"};int i;char row[32];
 for(i=0;i<7;i++){
  cli_terminal_feed(&cli_current->session.terminal,(const unsigned char *)cases[i],strlen(cases[i]));
  cli_follow=1;cli_view_render();if(!cli_matches_model())return check_failed(__LINE__);
 }
 for(i=0;i<160;i++){
  snprintf(row,sizeof(row),"\nrow %03d",i);cli_terminal_feed(&cli_current->session.terminal,(const unsigned char *)row,strlen(row));
  cli_follow=1;cli_view_render();if(!cli_matches_model())return check_failed(__LINE__);
 }
 return !value(cli_output,MUIA_TextEditor_UndoAvailable);
}
static int listed(const char *name)
{int i;for(i=0;i<file_count;i++)if(!strcmp(file_names[i],name))return 1;return 0;}
static int view_cache_checks(void)
{
 char path[PATH_SIZE],nested[PATH_SIZE],other[PATH_SIZE],*shown;unsigned long read,hits;BPTR f;int ok;struct DateStamp changed;
 join(path,current,"job.log");if(!save_text(path,"first log\n",128))return check_failed(__LINE__);
 join(path,current,"transcript.txt");if(!save_text(path,"agent answer\n",128))return check_failed(__LINE__);
 refresh_transcript();if(!log_view.text || strcmp(log_view.text,"first log\n"))return check_failed(__LINE__);
 read=log_view.read_bytes;refresh_transcript();
 if(log_view.read_bytes!=read)return check_failed(__LINE__);
 /* This target's stdio append mode fails with ERROR_INVALID_LOCK; native
  * read/write mode works. Use DOS directly to model the worker's growing log. */
 join(path,current,"job.log");f=Open(path,MODE_READWRITE);if(!f)return check_failed(__LINE__);
 ok=Seek(f,0,OFFSET_END)!=-1 && Write(f,"next log\n",9)==9;Close(f);
 if(!ok)return check_failed(__LINE__);refresh_transcript();job_output(log_view.text);
 shown=(char *)DoMethod(transcript,MUIM_TextEditor_ExportText);
 ok=shown && strstr(shown,"agent answer") && strstr(shown,"first log") && strstr(shown,"next log");
 if(shown)FreeVec(shown);if(!ok)return check_failed(__LINE__);
 shown=(char *)DoMethod(output,MUIM_TextEditor_ExportText);ok=shown && strstr(shown,"first log\nnext log");
 if(shown)FreeVec(shown);if(!ok)return check_failed(__LINE__);
 join(other,current,"other.log");if(!save_text(other,"other workspace\n",128))return check_failed(__LINE__);
 if(!log_view_read(&log_view,&view_store,other,1))return check_failed(__LINE__);
 read=log_view.read_bytes;hits=view_store.hits;
 if(!log_view_read(&log_view,&view_store,path,1) || read!=log_view.read_bytes || view_store.hits!=hits+1)return check_failed(__LINE__);
 if(strncmp(view_store.root,"RAM:TermicCache/",16) || !exists(view_store.root))return check_failed(__LINE__);
 join(nested,current,"catalog");if(!mkdir_safe(nested))return check_failed(__LINE__);
 join(path,nested,"main.c");if(!save_text(path,"int main(void){return 0;}\n",128))return check_failed(__LINE__);
 refresh_files();if(!listed("catalog/main.c"))return check_failed(__LINE__);
 hits=view_store.hits;refresh_files_mode(1);if(view_store.hits!=hits+1 || !listed("catalog/main.c"))return check_failed(__LINE__);
 join(path,nested,"added.c");if(!save_text(path,"/* new */\n",128))return check_failed(__LINE__);
 /* Exercise a nested metadata change even on coarse timestamp filesystems. */
 DateStamp(&changed);changed.ds_Days--;if(!SetFileDate(nested,&changed))return check_failed(__LINE__);
 refresh_files_mode(1);if(!listed("catalog/added.c"))return check_failed(__LINE__);
 if(!DeleteFile(path))return check_failed(__LINE__);refresh_files();if(listed("catalog/added.c"))return check_failed(__LINE__);
 join(path,current,"view-cache.txt");return save_text(path,"PASS RAM cache, append logs, catalogues and CLI patches\n",128);
}
int main(int argc,char **argv)
{
 char path[512],second[384],report[128],cache_root[160];int i,closed=1,old_cols;struct CliView *first;struct Window *window;
 struct IntuiMessage key;
 int compile=argc==4 && !strcmp(argv[3],"compile");
 if((argc!=3 && !compile) || !strstr(argv[2],"/Acceptance/") || strlen(argv[1])>383 || strlen(argv[2])>300)return 20;
 ((struct Process *)FindTask(NULL))->pr_WindowPtr=(APTR)-1;
 strcpy(fixture_worker,argv[1]);strcpy(project_root,argv[2]);strcpy(current,argv[2]);strcpy(project,argv[2]);
 snprintf(second,sizeof(second),"%s/other",current);mkdir_safe(second);
 MUIMasterBase=OpenLibrary("muimaster.library",21);IntuitionBase=(struct IntuitionBase *)OpenLibrary("intuition.library",37);
 GfxBase=(struct GfxBase *)OpenLibrary("graphics.library",37);DiskfontBase=OpenLibrary("diskfont.library",37);
 CHECK(MUIMasterBase && IntuitionBase && GfxBase && DiskfontBase);monitor_fixture=1;CHECK(build_ui());
 set(win,MUIA_Window_Title,"Termic: interactive CLI test");
 set(source,MUIA_TextEditor_Contents,"/* Unsaved editor text remains unchanged. */\n");set(source,MUIA_TextEditor_HasChanged,TRUE);
 CHECK(workspace_open_initial());
 {
  ULONG setting=0;
  CHECK(DoMethod(prompt,MUIM_GetConfigItem,TERMIC_TE_BLINK,&setting) && *(LONG *)setting==20);
  CHECK(DoMethod(transcript,MUIM_GetConfigItem,TERMIC_TE_BLINK,&setting) && !*(LONG *)setting);
 }
 workspace_select(0);set(win,MUIA_Window_ActiveObject,prompt);
 CHECK(input_blinks(prompt));
 workspace_select(1);pump_cli();set(win,MUIA_Window_ActiveObject,source);
 set(source,MUIA_TextEditor_CursorX,0);set(source,MUIA_TextEditor_CursorY,0);
 CHECK(input_blinks(source));
 workspace_select(UI_FILES);pump_cli();set(win,MUIA_Window_ActiveObject,newname);
 CHECK(input_blinks(newname));
 workspace_select(UI_CLI);for(i=0;i<5;i++)pump_cli();
 window=(struct Window *)value(win,MUIA_Window_Window);CHECK(window);
 ChangeWindowBox(window,0,30,1024,700);for(i=0;i<5;i++)pump_cli();
 set(source,MUIA_TextEditor_HasChanged,TRUE);CHECK(value(source,MUIA_TextEditor_HasChanged));
 line("Set uiprobe UI_PERSISTENT");CHECK(contains("uiprobe",300));
 line("Echo ${uiprobe}");CHECK(contains("UI_PERSISTENT",300));first=cli_current;
 CHECK(value(source,MUIA_TextEditor_HasChanged));
 /* Finish the real Shell prompt before mixing in synthetic history. */
 for(i=0;i<100 && !(cli_current->session.flags&CLI_WAITING);i++)pump_cli();
 CHECK(cli_current->session.flags&CLI_WAITING);
 /* Exercise a real console while the UI receives synthetic agent output.
    No provider, source edits, real jobs or network requests are involved. */
 {
  char capture[2048],*ptr=capture,*snapshot;
  struct DateStamp start,end;LONG elapsed;
  strcpy(jobs[0].path,current);jobs[0].active=1;status_refresh();
  if(compile){
   /* A real native build. No global assigns, environment or user projects. */
   join(path,current,"probe.c");
   CHECK(save_text(path,"extern int puts(const char *);\nint main(void){puts(\"NATIVE_TEST_42\");return 0;}\n",256));
   join(path,current,"cli-build");
   CHECK(save_text(path,
     "FailAt 10\nStack 262144\n"
     "Path SD032G:Termic-Amiga/Program/SDK/vbcc_bin_amigaos68k/bin ADD\n"
     "vbccm68k -quiet probe.c -o= probe.asm -O=1\n"
     "vasmm68k_mot -quiet -Fhunk -nowarn=62 probe.asm -o probe.o\n"
     "vlink -bamigahunk -x -Bstatic -Cvbcc -nostdlib -mrel "
     "SD032G:Termic-Amiga/Program/SDK/vbcc_target_m68k-amigaos/targets/m68k-amigaos/lib/startup.o "
     "probe.o -LSD032G:Termic-Amiga/Program/SDK/vbcc_target_m68k-amigaos/targets/m68k-amigaos/lib/ -lvc -o ProbeCli\n"
     "Protect ProbeCli +e\nProbeCli\n",1024));
  }
  line(compile?"Execute cli-build":"Echo BACKGROUND_CLI");
  set(win,MUIA_Window_ActiveObject,command);pump_cli();
  set(command,MUIA_String_Contents,"Echo unfinished");
  DateStamp(&start);
  for(i=0;i<32;i++){
   sprintf(ptr,"main.c:%d: worker progress\n",i+1);ptr+=strlen(ptr);
   job_output(capture);update_menus();cli_view_poll();
   if((i%4)==0)pump_cli();
  }
  DateStamp(&end);
  elapsed=((end.ds_Days-start.ds_Days)*1440+end.ds_Minute-start.ds_Minute)*60*TICKS_PER_SECOND+end.ds_Tick-start.ds_Tick;
  CHECK(contains(compile?"NATIVE_TEST_42":"BACKGROUND_CLI",compile?1200:300));
  CHECK(!strcmp((char *)value(command,MUIA_String_Contents),"Echo unfinished"));
  CHECK((Object *)value(win,MUIA_Window_ActiveObject)==command);
  CHECK(value(source,MUIA_TextEditor_HasChanged));
  snapshot=(char *)DoMethod(source,MUIM_TextEditor_ExportText);
  CHECK(snapshot && strstr(snapshot,"Unsaved editor text remains unchanged."));FreeVec(snapshot);
  set(command,MUIA_String_Contents,"");jobs[0].active=0;status_refresh();job_output("");
  snprintf(report,sizeof(report),"32 progress updates plus CLI, 8 pump delays: %ld ticks, Hz=%d, native build=%d\n",elapsed,TICKS_PER_SECOND,compile);
  join(path,current,"load-timing.txt");CHECK(save_text(path,report,128));
 }
 CHECK(menu_refresh_checks());CHECK(cli_refresh_checks());CHECK(cli_patch_checks());CHECK(view_cache_checks());
 strcpy(current,second);cli_view_select(current);CHECK(!cli_current);
 line("Echo SECOND_SHELL");CHECK(contains("SECOND_SHELL",300));CHECK(cli_current!=first);
 strcpy(current,argv[2]);cli_view_select(current);CHECK(cli_current==first);
 cli_terminal_feed(&cli_current->session.terminal,(const unsigned char *)"\033[3J\033[2J\033[H",11);
 line("Echo ${uiprobe}");CHECK(contains("UI_PERSISTENT",300));
 old_cols=cli_current->session.terminal.cols;
 ChangeWindowBox(window,0,30,340,280);for(i=0;i<20;i++)pump_cli();
 CHECK(cli_current->session.terminal.cols!=old_cols);
 workspace_select(1);pump_cli();CHECK(!cli_pane_visible());
 cli_terminal_feed(&cli_current->session.terminal,(const unsigned char *)"HIDDEN",6);
 cli_current->session.dirty=1;cli_view_poll();CHECK(cli_current->session.dirty);
 workspace_select(UI_CLI);pump_cli();CHECK(!cli_current->session.dirty);
 CHECK(cli_matches_model());
 job_output("main.c:4: warning\n");set(diagnostic_list,MUIA_List_Active,0);
 job_output("main.c:4: warning\nprogress\nutil.h:8: part");
 CHECK(diagnostic_count==2 && value(diagnostic_list,MUIA_List_Active)==0);
 job_output("main.c:4: warning\nprogress\nutil.h:8: partial\n");
 CHECK(diagnostic_count==2 && !strcmp(diagnostic_rows[1].message,"util.h:8: partial"));
 job_output("new build\n");CHECK(!diagnostic_count && !value(diagnostic_list,MUIA_List_Entries));
 ChangeWindowBox(window,0,30,800,600);for(i=0;i<20;i++)pump_cli();
 set(win,MUIA_Window_ActiveObject,cli_output);memset(&key,0,sizeof(key));key.IDCMPWindow=window;key.Class=IDCMP_RAWKEY;
 for(i=0;i<100 && !terminal_cursor.blink.running;i++)pump_cli();
 CHECK(terminal_cursor.blink.running && value(cli_output,MUIA_TextEditor_ReadOnly));
 {
  int lit=terminal_cursor.blink.lit;
  for(i=0;i<60 && terminal_cursor.blink.lit==lit;i++)pump_cli();
  CHECK(terminal_cursor.blink.lit!=lit && cli_matches_model());
 }
 i=terminal_cursor.blink.lit;
 DoMethod(cli_output,MUIM_Termic_Blink);
 CHECK(terminal_cursor.blink.lit!=i && cli_matches_model());
 DoMethod(cli_output,MUIM_Termic_Blink);
 CHECK(terminal_cursor.blink.lit==i && cli_matches_model());
 set(win,MUIA_Window_ActiveObject,command);pump_cli();
 CHECK(!terminal_cursor.blink.running);
 CHECK(((struct InputCaret *)INST_DATA(entry_class->mcc_Class,command))->running);
 CHECK(input_blinks(command));
 set(win,MUIA_Window_ActiveObject,cli_output);pump_cli();
 CHECK(!((struct InputCaret *)INST_DATA(entry_class->mcc_Class,command))->running);
 key.Code=0x20;CHECK(cli_view_keys(&key)); /* 'a' reaches cooked input through keymap.library. */
 key.Code=0x41;CHECK(cli_view_keys(&key)); /* backspace */
 line("Wait 30");for(i=0;i<20;i++)pump_cli();CHECK(!terminal_cursor.blink.running);cli_view_stop();
 line("Echo UI_STOP_OK");CHECK(contains("UI_STOP_OK",300));
 CHECK(!cli_pi_device_visible("TermicMissingPiFixture","C:Pi"));
 CHECK(!cli_pi_device_visible("PI0","C:TermicMissingPythonFixture"));
 CHECK(paste_fixture("Echo PASTE_OK\n"));CHECK(contains("PASTE_OK",300));
 CHECK(cli_pi_visible());set(command_mode,MUIA_Cycle_Active,3);cli_view_mode();CHECK(!value(cli_execute,MUIA_Disabled));
 line("");CHECK(contains(">>>",500));line("print(6 * 7)"); /* command field is raw REPL input once Pi owns the console. */
 CHECK(contains("42",300));
 CHECK(cli_view_input("\004",1));for(i=0;i<50;i++)pump_cli();
 set(command_mode,MUIA_Cycle_Active,0);line("Echo CLI_WINDOW_PASS");CHECK(contains("CLI_WINDOW_PASS",300));
 ChangeWindowBox(window,0,30,640,480);for(i=0;i<20;i++)pump_cli();
 cli_terminal_feed(&cli_current->session.terminal,(const unsigned char *)"\033[3J\033[2J\033[H",11);
 set(command_mode,MUIA_Cycle_Active,3);line("");CHECK(contains(">>>",500));
 line("print(6 * 7)");CHECK(contains("42",300));
 set(win,MUIA_Window_ActiveObject,cli_output);
 for(i=0;i<80 && !terminal_cursor.blink.running;i++)pump_cli();
 CHECK(terminal_cursor.shown && cli_pane_visible());
 CHECK((Object *)value(win,MUIA_Window_ActiveObject)==cli_output);
 CHECK(_window(cli_output)->Flags&WFLG_WINDOWACTIVE);
 CHECK(!cli_reading && !value(cli_output,MUIA_TextEditor_AreaMarked));
 CHECK(cli_current->session.flags&(CLI_WAITING|CLI_RAW));
 CHECK(!cli_current->session.dirty);
 CHECK(cli_display_first==value(cli_output,MUIA_TextEditor_Prop_First));
 CHECK(terminal_cursor.blink.running);
 {
  int x,y,height=value(cli_output,MUIA_TextEditor_Prop_DeltaFactor);
  LONG pixel;
  CHECK(terminal_caret(terminal_cursor.col,terminal_cursor.line,_font(cli_output)->tf_XSize,height,
         terminal_cursor.first,_mwidth(cli_output),_mheight(cli_output),&x,&y));
  pixel=ReadPixel(_rp(cli_output),_mleft(cli_output)+x,_mtop(cli_output)+y);
  DoMethod(cli_output,MUIM_Termic_Blink);
  CHECK(pixel!=ReadPixel(_rp(cli_output),_mleft(cli_output)+x,_mtop(cli_output)+y));
  CHECK(cli_matches_model());
 }
 /* Closing this live Pi REPL must deliver EOF and release both Shells. */
 join(path,argv[2],"window.ready");CHECK(save_text(path,"READY",32));
 for(i=0;i<6000;i++){pump_cli();join(path,argv[2],"window.close");if(exists(path))break;}
 CHECK(i<6000);
finish:
 if(app){
  cli_view_close();for(i=0;i<500;i++){pump_cli();if(cli_view_close())break;}closed=i<500;
 }
 strcpy(cache_root,view_store.root);view_cache_cleanup();
 if(*cache_root && exists(cache_root) && !failed)failed=__LINE__;
 snprintf(report,sizeof(report),"%s line=%d closed=%d\n",failed?"FAIL":"PASS",failed,closed);
 join(path,argv[2],"window.result");save_text(path,report,128);
 /* Never dispose a reply port or unload code owned by a running session. */
 while(app && !closed){pump_cli();closed=cli_view_close();}
 cli_view_cleanup();termic_monitor_close();
 if(app)MUI_DisposeObject(app);navigation_free_class();
 dispose_input_classes();
 if(workspace_class)__termic_mui_unclass(MUIMasterBase,workspace_class);
 if(board_list_class)__termic_mui_unclass(MUIMasterBase,board_list_class);
 if(action_icon_class)__termic_mui_unclass(MUIMasterBase,action_icon_class);
 if(bodyfont)CloseFont(bodyfont);if(codefont)CloseFont(codefont);
 if(DiskfontBase)CloseLibrary(DiskfontBase);if(GfxBase)CloseLibrary((struct Library *)GfxBase);
 if(IntuitionBase)CloseLibrary((struct Library *)IntuitionBase);if(MUIMasterBase)CloseLibrary(MUIMasterBase);
 return failed?20:0;
}
