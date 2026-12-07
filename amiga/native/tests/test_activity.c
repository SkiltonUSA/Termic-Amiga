/* Processor page lifecycle test: one parent window, no process signals. */
#define TERMIC_EMBEDDED
#include "../../apps/process-monitor/main.c"
#define assert(test) do { if(!(test)) { printf("ACTIVITY_CHECK_FAIL line %d\n",__LINE__); goto done; } } while(0)
struct Library *MUIMasterBase,*DiskfontBase;
struct IntuitionBase *IntuitionBase;
struct GfxBase *GfxBase;
int main(int argc,char **argv)
{
 char path[512];FILE *f;struct Window *iw;int wait;ULONG signals,id;
 Object *parent=NULL,*parentwin=NULL,*page;ULONG count,index;Row selected;int result=20,fixture;
 if(argc!=2 || !strstr(argv[1],"/Acceptance/") || strlen(argv[1])>300)return 20;
 ((struct Process *)FindTask(NULL))->pr_WindowPtr=(APTR)-1;
 MUIMasterBase=OpenLibrary("muimaster.library",21);
 IntuitionBase=(struct IntuitionBase *)OpenLibrary("intuition.library",37);
 GfxBase=(struct GfxBase *)OpenLibrary("graphics.library",37);
 DiskfontBase=OpenLibrary("diskfont.library",37);
 assert(MUIMasterBase && IntuitionBase && GfxBase && DiskfontBase);
 for(fixture=1;fixture>=0;--fixture) {
  parent=MUI_NewObject(MUIC_Application,MUIA_Application_Title,"Processor page checks",
   MUIA_Application_Base,"TERMICACTIVITYCHECK",TAG_DONE);assert(parent);
  page=termic_monitor_page(parent,fixture);assert(page);
  assert(termic_monitor_page(parent,fixture)==page && !win && !sample.installed);
  parentwin=mui_scroll_window(MUIA_Window_Title,"Termic processor page checks",
   MUIA_Window_RootObject,page,TAG_DONE);assert(parentwin);
  DoMethod(parent,OM_ADDMEMBER,parentwin);termic_monitor_attach(parentwin);
  SetAttrs(parentwin,MUIA_Window_Open,TRUE,TAG_DONE);
  GetAttr(MUIA_Window_Open,parentwin,&count);assert(count);
  termic_monitor_visible(1);
  if(fixture) {
   GetAttr(MUIA_List_Entries,list,&count);assert(count==3);
   assert(!zzvisible);assert(termic_monitor_event(TM_EVENT+10) && zzvisible);
   assert(strstr(armtext,"SYNTHETIC ZZ9000"));
   assert(termic_monitor_event(TM_EVENT+10) && !zzvisible);
   assert(!metrics_visible);assert(termic_monitor_event(TM_EVENT+11) && metrics_visible);
   GetAttr(MUIA_ShowMe,metrics_info,&count);assert(count);
   GetAttr(MUIA_Text_Contents,metrics_info,&count);assert(strstr((char *)count,"CPU MHz/temperature"));
   assert(termic_monitor_event(TM_EVENT+11) && !metrics_visible);
   selected=rows[0];SetAttrs(list,MUIA_List_Active,0,TAG_DONE);
   assert(termic_monitor_event(TM_EVENT+7));assert(rows[0].hits==30 && rows[2].hits==10);
   GetAttr(MUIA_List_Active,list,&index);assert(index==2 && same(&selected,&rows[index]));
   assert(termic_monitor_event(TM_EVENT+8));assert(rows[0].tracked==196608);
   assert(termic_monitor_event(TM_EVENT+9));assert(strstr(displayname(&rows[0]),"Demo1"));
   SetAttrs(list,MUIA_List_Active,0,TAG_DONE);details();
   assert(strstr(detailtext,"received: 00001000") && strstr(detailtext,"waiting: 00002000"));
   assert(strstr(summarytext,"Observed span: 2.00 s"));
   assert(termic_monitor_event(TM_EVENT+11));
   GetAttr(MUIA_Window_Window,parentwin,&count);iw=(struct Window *)count;assert(iw);
   ChangeWindowBox(iw,10,20,340,280);
   for(wait=0;wait<4;wait++){DoMethod(parent,MUIM_Application_NewInput,&signals);Delay(2);}
   assert(iw->Width<=1024 && iw->Height<=800);
   ChangeWindowBox(iw,10,20,1024,760);
   sprintf(path,"%s/window.ready",argv[1]);f=fopen(path,"w");assert(f);fputs("READY",f);fclose(f);
   for(wait=0;wait<6000;wait++) {
    while((id=DoMethod(parent,MUIM_Application_NewInput,&signals))!=0)termic_monitor_event(id);
    sprintf(path,"%s/window.close",argv[1]);f=fopen(path,"r");if(f){fclose(f);break;}Delay(2);
   }
   assert(wait<6000);
  } else {
   assert(sample.installed);Delay(60);termic_monitor_poll();assert(totalhits>0 && rowcount>0);
   Forbid();capture(&selected,FindTask(NULL),FALSE);
   count=FindTask(NULL)->tc_SigRecvd;index=FindTask(NULL)->tc_SigWait;Permit();
   assert(selected.received==count && selected.waiting==index);
  }
  termic_monitor_visible(0);assert(!sample.installed);
  Delay(60);termic_monitor_poll();assert(timerpending);
  termic_monitor_visible(1);assert(fixture || sample.installed);
  assert(termic_monitor_event(TM_EVENT+3) && paused && !sample.installed);
  termic_monitor_visible(0);termic_monitor_visible(1);assert(!sample.installed);
  assert(termic_monitor_event(TM_EVENT+3) && !paused);
  assert(!termic_monitor_event(1));
  termic_monitor_event(TM_EVENT+4);assert(win==parentwin); /* no parent disposal */
  termic_monitor_close();termic_monitor_close();
  assert(!win && !monitor_page && !sample.installed && !timerport && !termic_monitor_signals());
  GetAttr(MUIA_Window_Open,parentwin,&count);assert(count);
  MUI_DisposeObject(parent);parent=parentwin=NULL;
 }
 result=0;
done:
 termic_monitor_close();if(parent)MUI_DisposeObject(parent);
 if(DiskfontBase)CloseLibrary(DiskfontBase);if(GfxBase)CloseLibrary((struct Library *)GfxBase);
 if(IntuitionBase)CloseLibrary((struct Library *)IntuitionBase);if(MUIMasterBase)CloseLibrary(MUIMasterBase);
 sprintf(path,"%s/window.result",argv[1]);f=fopen(path,"w");
 if(f){fprintf(f,"%s line=0 closed=1",result?"FAIL":"PASS");fclose(f);}
 if(!result)puts("ACTIVITY_INTEGRATION_PASS");return result;
}
