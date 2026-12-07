/* Real Pi owner protocol through A314, isolated client records and MUI. */
static char fixture_worker[384],fixture_owner[280];
#define TERMIC_CLI_EXECUTABLE fixture_worker
#define TERMIC_ACCESS_COMMAND fixture_owner
#define TERMIC_APP_BASE "TERMICACCESSCHECK"
#define TERMIC_APP_TITLE "Termic pairing acceptance"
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
 if(strncmp(path,project_root,strlen(project_root)) || path[strlen(project_root)]!='/')return NULL;
 return read_text(path,limit);
}
static int failed;
#define CHECK(x) do{if(!(x)){failed=__LINE__;goto finish;}}while(0)
static void pump(void)
{
 ULONG id,signals;
 while((id=DoMethod(app,MUIM_Application_NewInput,&signals))!=0){if(id>=AC_OPEN && id<=AC_FORGET)access_event(id);}
 access_poll();Delay(2);
}
static int settled(void)
{int i;for(i=0;i<1000;i++){pump();if(access_ready && !access_waiting)return 1;if(!access_session.port)return 0;}return 0;}
static int count(const char *key){return cJSON_GetArraySize(cJSON_GetObjectItem(access_snapshot,key));}
int main(int argc,char **argv)
{
 char path[512],report[128],client[128],*expected; cJSON *row,*grant;int i,j,found,closed=0;struct Window *window;
 if(argc!=5 || !strstr(argv[3],"/Acceptance/") || strlen(argv[1])>383 || strlen(argv[2])>220 || strlen(argv[3])>300)return 20;
 /* Fixture Pi script path is supplied by the local harness, never a client. */
 for(i=0;argv[2][i];i++)if(!isalnum((unsigned char)argv[2][i]) && !strchr("/_-.",argv[2][i]))return 20;
 snprintf(fixture_owner,sizeof(fixture_owner),"C:Pi python3 %s",argv[2]);strcpy(fixture_worker,argv[1]);strcpy(project_root,argv[3]);
 ((struct Process *)FindTask(NULL))->pr_WindowPtr=(APTR)-1;
 MUIMasterBase=OpenLibrary("muimaster.library",21);IntuitionBase=(struct IntuitionBase *)OpenLibrary("intuition.library",37);
 GfxBase=(struct GfxBase *)OpenLibrary("graphics.library",37);DiskfontBase=OpenLibrary("diskfont.library",37);
 CHECK(MUIMasterBase && IntuitionBase && GfxBase && DiskfontBase);monitor_fixture=1;CHECK(build_ui());
 access_event(AC_OPEN);set(access_window,MUIA_Window_Title,"Termic: Pairing test");set(access_pages,MUIA_Group_ActivePage,1);pump();
 window=(struct Window *)value(access_window,MUIA_Window_Window);CHECK(window);ChangeWindowBox(window,20,30,800,650);pump();
 client[0]=0;
 access_event(AC_REFRESH);CHECK(settled());
 for(i=0;i<100;i++){
  found=-1;
  for(j=0;j<count("pending");j++){
   row=cJSON_GetArrayItem(cJSON_GetObjectItem(access_snapshot,"pending"),j);
   if(!strcmp(access_string(row,"name"),argv[4])){found=j;break;}
  }
  join(path,project_root,"expected-code");
  if(found>=0 && exists(path))break;
  Delay(25);pump();access_event(AC_REFRESH);CHECK(settled());
 }
 CHECK(found>=0);expected=read_text(path,32);CHECK(expected);
 set(access_pending_list,MUIA_List_Active,found);access_event(AC_SELECT);
 row=access_selected("pending",access_pending_list);
 CHECK(!strcmp(expected,access_string(row,"code")));free(expected);
 snprintf(client,sizeof(client),"%s",access_string(row,"client_id"));
 CHECK(strstr((char *)value(access_details,MUIA_Text_Contents),access_string(row,"code")));
 grant=cJSON_GetObjectItem(row,"scopes");CHECK(cJSON_GetArraySize(grant)==1);
 set(access_grant,MUIA_Cycle_Active,0);access_event(AC_APPROVE);CHECK(settled());
 join(path,project_root,"window.approved");CHECK(save_text(path,"APPROVED",32));
 for(i=0;i<3000;i++){pump();join(path,project_root,"window.revoke");if(exists(path))break;}CHECK(i<3000);
 found=-1;
 for(j=0;j<count("clients");j++){
  row=cJSON_GetArrayItem(cJSON_GetObjectItem(access_snapshot,"clients"),j);
  if(!strcmp(access_string(row,"id"),client)){found=j;break;}
 }
 CHECK(found>=0);set(access_client_list,MUIA_List_Active,found);access_event(AC_REVOKE);CHECK(settled());
 join(path,project_root,"window.revoked");CHECK(save_text(path,"REVOKED",32));
 for(i=0;i<3000;i++){pump();join(path,project_root,"window.close");if(exists(path))break;}CHECK(i<3000);
 set(access_client_list,MUIA_List_Active,found);access_event(AC_FORGET);CHECK(settled());

finish:
 for(i=0;i<500;i++){if(access_close()){closed=1;break;}pump();}
 snprintf(report,sizeof(report),"%s line=%d closed=%d",failed?"FAIL":"PASS",failed,closed);
 join(path,argv[3],"window.result");save_text(path,report,128);
 while(!closed){pump();closed=access_close();}
 access_cleanup();cli_view_cleanup();termic_monitor_close();if(app)MUI_DisposeObject(app);navigation_free_class();
 if(keyeditor_class)__termic_mui_unclass(MUIMasterBase,keyeditor_class);
 if(workspace_class)__termic_mui_unclass(MUIMasterBase,workspace_class);
 if(board_list_class)__termic_mui_unclass(MUIMasterBase,board_list_class);
 if(action_icon_class)__termic_mui_unclass(MUIMasterBase,action_icon_class);
 if(bodyfont)CloseFont(bodyfont);if(codefont)CloseFont(codefont);
 if(DiskfontBase)CloseLibrary(DiskfontBase);if(GfxBase)CloseLibrary((struct Library *)GfxBase);
 if(IntuitionBase)CloseLibrary((struct Library *)IntuitionBase);if(MUIMasterBase)CloseLibrary(MUIMasterBase);
 return failed?20:0;
}
