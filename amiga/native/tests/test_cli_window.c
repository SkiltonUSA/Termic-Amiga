/* End-to-end MUI CLI fixture: real Shells, isolated drawers, synthetic text. */
static char fixture_worker[384];
#define TERMIC_CLI_EXECUTABLE fixture_worker
#define TERMIC_APP_BASE "TERMICCLICHECK"
#define TERMIC_APP_TITLE "Termic CLI acceptance"
#define main termic_workspace_main
#include "../gui.c"
#undef main
static int failed;
#define CHECK(x) do{if(!(x)){failed=__LINE__;goto finish;}}while(0)
static void pump_cli(void)
{
 ULONG signals,id;
 while((id=DoMethod(app,MUIM_Application_NewInput,&signals))!=0){workspace_event(id);termic_monitor_event(id);if(id==CLI_MODE)cli_view_mode();}
 workspace_layout();cli_view_poll();Delay(2);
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
int main(int argc,char **argv)
{
 char path[512],second[384],report[128];int i,closed=1,old_cols;struct CliView *first;struct Window *window;
 struct IntuiMessage key;
 if(argc!=3 || !strstr(argv[2],"/Acceptance/") || strlen(argv[1])>383 || strlen(argv[2])>300)return 20;
 ((struct Process *)FindTask(NULL))->pr_WindowPtr=(APTR)-1;
 strcpy(fixture_worker,argv[1]);strcpy(project_root,argv[2]);strcpy(current,argv[2]);strcpy(project,argv[2]);
 snprintf(second,sizeof(second),"%s/other",current);mkdir_safe(second);
 MUIMasterBase=OpenLibrary("muimaster.library",21);IntuitionBase=(struct IntuitionBase *)OpenLibrary("intuition.library",37);
 GfxBase=(struct GfxBase *)OpenLibrary("graphics.library",37);DiskfontBase=OpenLibrary("diskfont.library",37);
 CHECK(MUIMasterBase && IntuitionBase && GfxBase && DiskfontBase);monitor_fixture=1;CHECK(build_ui());
 set(win,MUIA_Window_Title,"Termic: interactive CLI test");
 set(source,MUIA_TextEditor_Contents,"/* Unsaved editor text remains unchanged. */\n");set(source,MUIA_TextEditor_HasChanged,TRUE);
 CHECK(workspace_open_initial());workspace_select(UI_CLI);for(i=0;i<5;i++)pump_cli();
 window=(struct Window *)value(win,MUIA_Window_Window);CHECK(window);
 ChangeWindowBox(window,0,30,1024,700);for(i=0;i<5;i++)pump_cli();
 set(source,MUIA_TextEditor_HasChanged,TRUE);CHECK(value(source,MUIA_TextEditor_HasChanged));
 line("Set uiprobe UI_PERSISTENT");CHECK(contains("uiprobe",300));
 line("Echo ${uiprobe}");CHECK(contains("UI_PERSISTENT",300));first=cli_current;
 CHECK(value(source,MUIA_TextEditor_HasChanged));
 strcpy(current,second);cli_view_select(current);CHECK(!cli_current);
 line("Echo SECOND_SHELL");CHECK(contains("SECOND_SHELL",300));CHECK(cli_current!=first);
 strcpy(current,argv[2]);cli_view_select(current);CHECK(cli_current==first);
 cli_terminal_feed(&cli_current->session.terminal,(const unsigned char *)"\033[3J\033[2J\033[H",11);
 line("Echo ${uiprobe}");CHECK(contains("UI_PERSISTENT",300));
 old_cols=cli_current->session.terminal.cols;
 ChangeWindowBox(window,0,30,340,280);for(i=0;i<20;i++)pump_cli();
 CHECK(cli_current->session.terminal.cols!=old_cols);
 ChangeWindowBox(window,0,30,800,600);for(i=0;i<20;i++)pump_cli();
 set(win,MUIA_Window_ActiveObject,cli_output);memset(&key,0,sizeof(key));key.IDCMPWindow=window;key.Class=IDCMP_RAWKEY;
 key.Code=0x20;CHECK(cli_view_keys(&key)); /* 'a' reaches cooked input through keymap.library. */
 key.Code=0x41;CHECK(cli_view_keys(&key)); /* backspace */
 line("Wait 30");for(i=0;i<20;i++)pump_cli();cli_view_stop();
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
 /* Closing this live Pi REPL must deliver EOF and release both Shells. */
 join(path,argv[2],"window.ready");CHECK(save_text(path,"READY",32));
 for(i=0;i<6000;i++){pump_cli();join(path,argv[2],"window.close");if(exists(path))break;}
 CHECK(i<6000);
finish:
 if(app){
  cli_view_close();for(i=0;i<500;i++){pump_cli();if(cli_view_close())break;}closed=i<500;
 }
 snprintf(report,sizeof(report),"%s line=%d closed=%d\n",failed?"FAIL":"PASS",failed,closed);
 join(path,argv[2],"window.result");save_text(path,report,128);
 /* Never dispose a reply port or unload code owned by a running session. */
 while(app && !closed){pump_cli();closed=cli_view_close();}
 cli_view_cleanup();termic_monitor_close();
 if(app)MUI_DisposeObject(app);navigation_free_class();
 if(keyeditor_class)__termic_mui_unclass(MUIMasterBase,keyeditor_class);
 if(workspace_class)__termic_mui_unclass(MUIMasterBase,workspace_class);
 if(board_list_class)__termic_mui_unclass(MUIMasterBase,board_list_class);
 if(action_icon_class)__termic_mui_unclass(MUIMasterBase,action_icon_class);
 if(bodyfont)CloseFont(bodyfont);if(codefont)CloseFont(codefont);
 if(DiskfontBase)CloseLibrary(DiskfontBase);if(GfxBase)CloseLibrary((struct Library *)GfxBase);
 if(IntuitionBase)CloseLibrary((struct Library *)IntuitionBase);if(MUIMasterBase)CloseLibrary(MUIMasterBase);
 return failed?20:0;
}
