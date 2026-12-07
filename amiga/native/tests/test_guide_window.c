/* Actual MUI/TextEditor hit testing with private synthetic guide contents.
 * No user project, settings or clipboard contents are read or changed. */
#define TERMIC_APP_BASE "TERMICGUIDECHECK"
#define TERMIC_APP_TITLE "Termic Guide acceptance"
#define profiles_load fixture_profiles
#define read_text fixture_read
#define main termic_workspace_main
#include "../gui.c"
#undef main
#undef profiles_load
#undef read_text
char *read_text(const char *,size_t);
int fixture_profiles(struct AgentProfiles *p){profiles_defaults(p);return 1;}
char *fixture_read(const char *path,size_t limit)
{
 char mapped[PATH_SIZE];
 if(!strcmp(path,"Termic:Termic.guide")){join(mapped,project_root,"Termic.guide");return read_text(mapped,limit);}
 if(strncmp(path,project_root,strlen(project_root)) || path[strlen(project_root)]!='/')return NULL;
 return read_text(path,limit);
}
static int failed;
#define CHECK(x) do{if(!(x)){failed=__LINE__;goto finish;}}while(0)
static void pump(void)
{
 ULONG id,signals;int i;
 for(i=0;i<4;i++){
  while((id=DoMethod(app,MUIM_Application_NewInput,&signals))!=0){guide_event(id);workspace_event(id);}
  Delay(2);
 }
}
static void pointer(int code,int x,int y,int qualifier)
{
 static ULONG tick;struct IntuiMessage im;struct MUIP_HandleEvent event;
 memset(&im,0,sizeof(im));memset(&event,0,sizeof(event));
 im.Class=IDCMP_MOUSEBUTTONS;im.Code=code;im.MouseX=x;im.MouseY=y;im.Qualifier=qualifier;
 im.IDCMPWindow=(struct Window *)value(guide_window,MUIA_Window_Window);
 /* Separate synthetic clicks, avoiding the system double-click threshold. */
 im.Seconds=++tick;im.Micros=0;
 event.MethodID=MUIM_HandleEvent;event.imsg=&im;event.muikey=MUIKEY_NONE;
 DoMethodA(guide_text,(Msg)&event);
}
/* Probe through the real font/layout mapping, not an assumed cell width. */
static int locate(int link,int *px,int *py)
{
 int x,y,right,bottom;struct Window *window=(struct Window *)value(guide_window,MUIA_Window_Window);
 right=_mright(guide_text);bottom=_mbottom(guide_text);
 if(right>window->Width-window->BorderRight)right=window->Width-window->BorderRight;
 if(bottom>window->Height-window->BorderBottom)bottom=window->Height-window->BorderBottom;
 for(y=_mtop(guide_text)+2;y<bottom-2;y+=4)
  for(x=_mleft(guide_text)+2;x<right-2;x+=6){
   pointer(SELECTDOWN,x,y,IEQUALIFIER_CONTROL);
   pointer(SELECTUP,x,y,IEQUALIFIER_CONTROL);
   if(guide_cursor_link()==link){*px=x;*py=y;return 1;}
  }
 return 0;
}
int main(int argc,char **argv)
{
 char path[512],report[100];int i,x,y,start,origin;struct Window *window;
 static const char fixture[]="@NODE MAIN \"Click test\"\nPlain words: Same label\n\n"
  "\tA long introduction wraps on a narrow screen before the orange topic: @{\"Same label opens the second chapter\" LINK Second}.\n"
  "\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n\n"
  "Scroll here: @{\"Lower topic\" LINK Second}\n@ENDNODE\n"
  "@NODE Second \"Second chapter\"\nArrived safely. @{\"Contents\" LINK MAIN}\n@ENDNODE\n";
 if(argc!=2 || !strstr(argv[1],"/Acceptance/") || strlen(argv[1])>300)return 20;
 ((struct Process *)FindTask(NULL))->pr_WindowPtr=(APTR)-1;strcpy(project_root,argv[1]);
 MUIMasterBase=OpenLibrary("muimaster.library",21);IntuitionBase=(struct IntuitionBase *)OpenLibrary("intuition.library",37);
 GfxBase=(struct GfxBase *)OpenLibrary("graphics.library",37);DiskfontBase=OpenLibrary("diskfont.library",37);
 CHECK(MUIMasterBase && IntuitionBase && GfxBase && DiskfontBase);monitor_fixture=1;CHECK(build_ui());
 open_help();CHECK(guide_window);set(guide_window,MUIA_Window_Title,"Termic: Guide link test");
 pump();CHECK(value(guide_window,MUIA_Window_Open));
 window=(struct Window *)value(guide_window,MUIA_Window_Window);CHECK(window);
 ChangeWindowBox(window,40,40,640,480);pump();
 /* Shipped manual: click Start and return using history, then selector. */
 origin=guide_find(&guide_doc,"MAIN");start=guide_find(&guide_doc,"Start");
 for(i=0;i<guide_link_count;i++)if(guide_targets[i].target==start)break;
 CHECK(i<guide_link_count);CHECK(locate(i,&x,&y));
 pointer(SELECTDOWN,x,y,0);pointer(SELECTUP,x,y,0);pump();CHECK(guide_current==start);
 guide_event(HG_BACK);CHECK(guide_current==origin);
 set(guide_links,MUIA_Cycle_Active,i);guide_event(HG_LINK);CHECK(guide_current==start);
 /* Replace only the in-memory document with a wrap/scroll test. */
 guide_history_count=0;CHECK(guide_parse(&guide_doc,fixture));
 CHECK(guide_show(0,0));ChangeWindowBox(window,40,40,340,280);pump();
 CHECK(window->Width==340 && window->Height==280);
 SetAttrs(guide_text,MUIA_TextEditor_CursorY,guide_targets[0].line,
  MUIA_TextEditor_CursorX,guide_targets[0].column+20,TAG_DONE);pump();
 CHECK(locate(0,&x,&y));
 CHECK(value(guide_text,MUIA_TextEditor_CursorY)==guide_targets[0].line);
 pointer(SELECTDOWN,x,y,0);pointer(SELECTUP,x,y,0);pump();CHECK(guide_current==1);
 guide_event(HG_BACK);pump();CHECK(guide_current==0);
 /* Plain label at the beginning is not a link. */
 set(guide_text,MUIA_TextEditor_Prop_First,0);pump();
 pointer(SELECTDOWN,_mleft(guide_text)+5,_mtop(guide_text)+3,0);
 pointer(SELECTUP,_mleft(guide_text)+5,_mtop(guide_text)+3,0);pump();CHECK(guide_current==0);
 SetAttrs(guide_text,MUIA_TextEditor_CursorY,guide_targets[0].line,
  MUIA_TextEditor_CursorX,guide_targets[0].column+20,TAG_DONE);pump();
 CHECK(locate(0,&x,&y));pointer(SELECTDOWN,x,y,0);
 pointer(SELECTUP,x+12,y,0);pump();CHECK(guide_current==0); /* Drag does not navigate. */
 SetAttrs(guide_text,MUIA_TextEditor_CursorY,guide_targets[1].line,
  MUIA_TextEditor_CursorX,guide_targets[1].column,TAG_DONE);pump();
 CHECK(value(guide_text,MUIA_TextEditor_Prop_First)>0);CHECK(locate(1,&x,&y));
 pointer(SELECTDOWN,x,y,0);pointer(SELECTUP,x,y,0);pump();CHECK(guide_current==1);
 /* Return uses the link under the logical cursor. */
 set(guide_window,MUIA_Window_ActiveObject,guide_text);
 SetAttrs(guide_text,MUIA_TextEditor_CursorY,0,MUIA_TextEditor_CursorX,16,TAG_DONE);
 {struct IntuiMessage key;memset(&key,0,sizeof(key));key.IDCMPWindow=window;key.Class=IDCMP_RAWKEY;key.Code=0x44;
  CHECK(guide_key_event(&key));pump();CHECK(guide_current==0);}
 /* Reload shipped contents for the evidence frame. */
 {char *text;join(path,project_root,"Termic.guide");text=read_text(path,GUIDE_LIMIT);CHECK(text);
  i=guide_parse(&guide_doc,text);free(text);CHECK(i);}
 guide_history_count=0;CHECK(guide_show(guide_find(&guide_doc,"MAIN"),0));
 ChangeWindowBox(window,40,40,640,480);pump();
 join(path,project_root,"window.ready");CHECK(save_text(path,"READY",32));
 for(i=0;i<3000;i++){pump();join(path,project_root,"window.close");if(exists(path))break;}
 CHECK(i<3000);
finish:
 cli_view_cleanup();termic_monitor_close();if(app)MUI_DisposeObject(app);navigation_free_class();guide_free(&guide_doc);
 if(keyeditor_class)__termic_mui_unclass(MUIMasterBase,keyeditor_class);
 if(workspace_class)__termic_mui_unclass(MUIMasterBase,workspace_class);
 if(board_list_class)__termic_mui_unclass(MUIMasterBase,board_list_class);
 if(action_icon_class)__termic_mui_unclass(MUIMasterBase,action_icon_class);
 if(bodyfont)CloseFont(bodyfont);if(codefont)CloseFont(codefont);
 if(DiskfontBase)CloseLibrary(DiskfontBase);if(GfxBase)CloseLibrary((struct Library *)GfxBase);
 if(IntuitionBase)CloseLibrary((struct Library *)IntuitionBase);if(MUIMasterBase)CloseLibrary(MUIMasterBase);
 snprintf(report,sizeof(report),"%s line=%d closed=1",failed?"FAIL":"PASS",failed);
 join(path,argv[1],"window.result");save_text(path,report,100);puts(report);return failed?20:0;
}
