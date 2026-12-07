/* Pi owner channel: asynchronous TermicCLI session, never A314 I/O on MUI. */
#include "access_protocol.h"
#ifndef TERMIC_ACCESS_COMMAND
#define TERMIC_ACCESS_COMMAND "C:Pi python3 .local/lib/termic-relay/mcp_admin.py"
#endif
static Object *access_pending_list,*access_client_list,*access_grant,*access_note,*access_details;
static Object *access_refresh,*access_approve,*access_deny,*access_revoke,*access_forget;
static struct CliSession access_session;
static struct AccessFrame access_frame;
static cJSON *access_snapshot,*access_received;
static char access_nonce[25];
static unsigned access_serial,access_waiting;
static ULONG access_started;
static int access_sent,access_ready,access_stopping;
static const char *access_grants[]={"Read only","Read and control",NULL};
static ULONG access_seconds(void)
{struct DateStamp d;DateStamp(&d);return d.ds_Days*86400UL+d.ds_Minute*60UL+d.ds_Tick/TICKS_PER_SECOND;}
static void access_note_set(const char *s){if(access_note)set(access_note,MUIA_Text_Contents,s);}
static void access_buttons(void)
{
 int ready=access_ready && !access_waiting && !access_stopping;
 set(access_approve,MUIA_Disabled,!ready);set(access_deny,MUIA_Disabled,!ready);
 set(access_revoke,MUIA_Disabled,!ready);set(access_forget,MUIA_Disabled,!ready);
 set(access_refresh,MUIA_Disabled,access_waiting || access_stopping);
}
static const char *access_string(cJSON *o,const char *key)
{cJSON *v=cJSON_GetObjectItem(o,key);return cJSON_IsString(v)?v->valuestring:"";}
static void access_display_name(char *out,unsigned size,const char *name)
{unsigned i;for(i=0;i+1<size && name[i];i++)out[i]=(unsigned char)name[i]>=32 && (unsigned char)name[i]<127?name[i]:'?';out[i]=0;}
static cJSON *access_selected(const char *key,Object *list)
{
 LONG index=value(list,MUIA_List_Active);cJSON *rows=access_snapshot?cJSON_GetObjectItem(access_snapshot,key):NULL;
 return index>=0?cJSON_GetArrayItem(rows,index):NULL;
}
static int access_has_scope(cJSON *row,const char *scope)
{
 cJSON *values=cJSON_GetObjectItem(row,"scopes"),*item;int i;
 for(i=0;(item=cJSON_GetArrayItem(values,i))!=NULL;i++)if(cJSON_IsString(item) && !strcmp(item->valuestring,scope))return 1;
 return 0;
}
static void access_selection(void)
{
 cJSON *row=access_selected("pending",access_pending_list);char text[320],name[81];
 if(!row){set(access_details,MUIA_Text_Contents,"Select a pending client and compare its code before approving.");return;}
 access_display_name(name,sizeof(name),access_string(row,"name"));
 snprintf(text,sizeof(text),"Unverified name: %s\nPairing code: %s\nRequested access: %s",name,access_string(row,"code"),
  access_has_scope(row,"amiga:control")?(access_has_scope(row,"amiga:read")?"read and control":"control only"):"read only");
 set(access_details,MUIA_Text_Contents,text);
 set(access_grant,MUIA_Cycle_Active,access_has_scope(row,"amiga:read")?0:1);
 set(access_grant,MUIA_Disabled,!access_has_scope(row,"amiga:read") || !access_has_scope(row,"amiga:control"));
}
static int access_render(cJSON *data)
{
 cJSON *rows,*row;char line[192],name[81];int i;
 if(!cJSON_IsObject(data) || !cJSON_IsArray(cJSON_GetObjectItem(data,"pending")) ||
    !cJSON_IsArray(cJSON_GetObjectItem(data,"clients")))return 0;
 cJSON_Delete(access_snapshot);access_snapshot=cJSON_Duplicate(data,1);
 DoMethod(access_pending_list,MUIM_List_Clear);DoMethod(access_client_list,MUIM_List_Clear);
 rows=cJSON_GetObjectItem(data,"pending");
 for(i=0;(row=cJSON_GetArrayItem(rows,i))!=NULL;i++){
  access_display_name(name,sizeof(name),access_string(row,"name"));
  snprintf(line,sizeof(line),"%s  |  %s",access_string(row,"code"),name);
  DoMethod(access_pending_list,MUIM_List_InsertSingle,line,MUIV_List_Insert_Bottom);
 }
 rows=cJSON_GetObjectItem(data,"clients");
 for(i=0;(row=cJSON_GetArrayItem(rows,i))!=NULL;i++){
  access_display_name(name,sizeof(name),access_string(row,"name"));
  snprintf(line,sizeof(line),"%s  |  %s",cJSON_IsTrue(cJSON_GetObjectItem(row,"enabled"))?"Paired":"Unpaired",name);
  DoMethod(access_client_list,MUIM_List_InsertSingle,line,MUIV_List_Insert_Bottom);
 }
 access_selection();return 1;
}
static void access_frame_received(void *unused,const char *json)
{
 cJSON *message=cJSON_Parse(json),*id;(void)unused;
 if(!message)return;id=cJSON_GetObjectItem(message,"id");
 if(cJSON_IsNumber(id) && ((id->valuedouble==0 && !access_ready) || (access_waiting && id->valuedouble==access_waiting))){
  cJSON_Delete(access_received);access_received=message;
 } else cJSON_Delete(message);
}
static void access_bytes(void *unused,const unsigned char *bytes,ULONG size)
{(void)unused;access_frame_feed(&access_frame,bytes,size,access_frame_received,NULL);}
static int access_close(void)
{
 access_stopping=1;access_ready=0;
 if(access_session.port){
  cli_session_poll(&access_session);
  if(!access_session.exited && !access_session.closing)cli_session_send(&access_session,CLI_CLOSE,NULL,0,0,0);
  if(!cli_session_dispose(&access_session))return 0;
 }
 access_frame_free(&access_frame);cJSON_Delete(access_received);access_received=NULL;
 access_waiting=0;access_sent=0;access_stopping=0;return 1;
}
static void access_cleanup(void)
{access_close();cJSON_Delete(access_snapshot);access_snapshot=NULL;}
static int access_connect(void)
{
 struct DateStamp stamp;
 if(access_session.port)return !access_stopping;
 if(!cli_pi_visible()){access_note_set("Pi unavailable. Mount PI0: and load C:Pi, then Refresh.");return 0;}
 DateStamp(&stamp);snprintf(access_nonce,sizeof(access_nonce),"%08lx%08lx%08lx",(ULONG)FindTask(NULL),(ULONG)stamp.ds_Minute,(ULONG)stamp.ds_Tick);
 if(!access_frame_init(&access_frame,access_nonce))return 0;
 if(!cli_session_start(&access_session,TERMIC_CLI_EXECUTABLE,"Termic:")){
  access_frame_free(&access_frame);access_note_set("Cannot start the Pi owner channel. Check TermicCLI.");return 0;
 }
 access_session.output=access_bytes;access_started=access_seconds();access_ready=0;access_sent=0;
 access_waiting=0;access_note_set("Connecting to the Pi owner service...");arm_timer();access_buttons();return 1;
}
static void access_request(const char *action,cJSON *row)
{
 cJSON *request,*grant;char *wire;unsigned n;int sent;
 if(!access_ready || access_waiting || access_stopping)return;
 request=cJSON_CreateObject();if(!request)return;
 if(++access_serial>2147483647UL)access_serial=1;
 cJSON_AddNumberToObject(request,"id",access_serial);cJSON_AddStringToObject(request,"action",action);
 if(!strcmp(action,"approve") || !strcmp(action,"deny")){
  cJSON_AddStringToObject(request,"request",access_string(row,"id"));
  if(!strcmp(action,"approve")){
   cJSON_AddStringToObject(request,"code",access_string(row,"code"));
   grant=cJSON_CreateArray();if(access_has_scope(row,"amiga:read"))cJSON_AddItemToArray(grant,cJSON_CreateString("amiga:read"));
   if(value(access_grant,MUIA_Cycle_Active) && access_has_scope(row,"amiga:control"))cJSON_AddItemToArray(grant,cJSON_CreateString("amiga:control"));
   cJSON_AddItemToObject(request,"scopes",grant);
  }
 } else if(strcmp(action,"list"))cJSON_AddStringToObject(request,"client",access_string(row,"id"));
 wire=cJSON_PrintUnformatted(request);cJSON_Delete(request);if(!wire)return;
 n=strlen(wire);if(n>=TERMIC_CLI_CHUNK){free(wire);return;}
 {char packet[TERMIC_CLI_CHUNK];memcpy(packet,wire,n);packet[n++]='\n';sent=cli_session_send(&access_session,CLI_INPUT,packet,n,0,0);}
 free(wire);
 if(sent){access_waiting=access_serial;access_started=access_seconds();access_note_set("Waiting for Pi confirmation...");arm_timer();}
 else access_note_set("Owner channel busy. No request sent; try again.");
 access_buttons();
}
static ULONG access_signals(void){return cli_session_signals(&access_session);}
static int access_busy(void){return access_session.port && (!access_ready || access_waiting || access_stopping);}
static void access_poll(void)
{
 cJSON *reply,*data;char command_line[384];
 if(!access_session.port)return;
 cli_session_poll(&access_session);
 if(access_stopping){access_close();access_buttons();return;}
 if(access_session.exited || access_session.error || access_frame.failed){
  access_note_set("Pi owner channel ended or failed. Refresh to reconnect; changes are never replayed.");access_close();access_buttons();return;
 }
 if(!access_sent && (access_session.flags&CLI_READY)){
  snprintf(command_line,sizeof(command_line),"%s --nonce %s\n",TERMIC_ACCESS_COMMAND,access_nonce);
  if(cli_session_send(&access_session,CLI_INPUT,command_line,strlen(command_line),0,0))access_sent=1;
 }
 if(access_received){
  reply=access_received;access_received=NULL;access_waiting=0;
  if(cJSON_IsTrue(cJSON_GetObjectItem(reply,"ok"))){
   data=cJSON_GetObjectItem(reply,"data");access_ready=access_render(data);
   access_note_set(!access_ready?"Invalid owner response; close and reconnect.":
     !strcmp(access_string(data,"enforcement"),"required")?"Gateway requires paired access. Compare client codes before approval.":
     !strcmp(access_string(data,"enforcement"),"legacy")?"Gateway still uses legacy access. Pairing grants are not enforced until migration.":
     "Gateway status unavailable. These records do not confirm that access is enforced.");
  } else access_note_set("Request refused or expired. Refresh before making another decision.");
  cJSON_Delete(reply);access_buttons();
 }
 if(access_busy() && (ULONG)(access_seconds()-access_started)>30){
  access_note_set("Pi response timed out. Refresh to inspect actual state; do not repeat an uncertain approval.");
  access_close();access_buttons();
 }
}
