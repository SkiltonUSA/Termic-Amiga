static Object *access_window, *access_enabled;
enum
{
    AC_OPEN = 2100,
    AC_SAVE,
    AC_USE,
    AC_CANCEL, AC_REFRESH, AC_SELECT, AC_APPROVE, AC_DENY, AC_REVOKE, AC_FORGET
};
#include "access_pairing_ui.h"
static Object *access_pages;
static Object *build_access_window(void)
{
    Object *o,*titles;
    static char commands[256];
    snprintf(commands,sizeof(commands),
        "Termic:TermicMCP%s --stdio\nOne JSON-RPC message per line.\n"
        "Termic:TermicMCP%s --request request.json --reply reply.json",
        app_profile.args,app_profile.args);
    titles=MUI_NewObject("Title.mui",Child,label("Native tools"),Child,label("Paired clients"),TAG_DONE);
    if(!titles)return NULL;
    o=ResponsiveWindowObject,MUIA_Window_Title,"Termic: Agent access",MUIA_Window_ID,MAKE_ID('T','M','C','P'),
      MUIA_Window_Width,900,MUIA_Window_Height,600,WindowContents,VGroup,
      InnerSpacing(10,10),MUIA_Group_Spacing,6,
      Child,label("\33bAgent access: MCP & CLI"),
      Child,access_pages=VGroup,MUIA_Group_PageMode,TRUE,Child,titles,
       Child,VGroup,InnerSpacing(8,8),
        Child,HGroup,Child,label("Enable native Amiga MCP tools"),Child,access_enabled=cycle(yesno),End,
        Child,label("Workspaces, tasks, prompts, status, builds, source files and scratchpads.\n"
          "Native MCP writes use isolated tasks and refuse busy/editor-selected tasks.\n"
          "API keys, profile environment values and arbitrary shell commands are not exposed."),
        Child,label("\33bNative connection"),
        Child,label(commands),
        Child,label("Save keeps this switch; Use lasts until reboot.\n"
          "Disabling rejects new native tool calls; running workers continue.\n"
          "The Pi gateway's client grants are managed separately in Paired clients."),Child,HVSpace,End,
       Child,VGroup,InnerSpacing(8,8),MUIA_Group_Spacing,4,
        Child,label("Connect your MCP client to the Mac/Windows adapter on port 55110.\n"
          "Refresh discovers registered clients and pending requests on the Pi."),
        Child,HGroup,Child,access_refresh=button("Refresh / Connect Pi",AC_REFRESH),Child,HVSpace,End,
        Child,label("Pending requests (names are unverified)"),Child,list(&access_pending_list),
        Child,access_details=elastic_label("Select a pending client and compare its code before approving."),
        Child,HGroup,Child,access_grant=cycle(access_grants),
         Child,access_approve=button("Approve",AC_APPROVE),Child,access_deny=button("Decline",AC_DENY),End,
        Child,label("Registered clients"),Child,list(&access_client_list),
        Child,HGroup,Child,access_revoke=button("Revoke access",AC_REVOKE),
         Child,access_forget=button("Forget client",AC_FORGET),Child,HVSpace,End,
        Child,access_note=elastic_label("Pi owner service not connected. Refresh to inspect access records."),
        Child,label("Pairing decisions are saved immediately. Revocation blocks new calls;\n"
          "already-running operations may finish. Cancel does not undo a pairing decision."),End,End,
      Child,HGroup,MUIA_Group_Spacing,6,Child,button("Save",AC_SAVE),Child,button("Use",AC_USE),
       Child,button("Cancel",AC_CANCEL),Child,HVSpace,End,End,End;
    if(o){
      DoMethod(app,OM_ADDMEMBER,o);notify(o,MUIA_Window_CloseRequest,TRUE,AC_CANCEL);
      notify(access_pending_list,MUIA_List_Active,MUIV_EveryTime,AC_SELECT);access_buttons();
    }
    return o;
}
static void access_event(int id)
{
    char *s; cJSON *row;
    int ok = 1;
    if (id == AC_OPEN)
    {
        s = read_preference("mcp-enabled", 8);
        set(access_enabled, MUIA_Cycle_Active, s && !strcmp(s, "1"));
        free(s);
        set(access_window, MUIA_Window_Open, TRUE);
        return;
    }
    if(id==AC_REFRESH){
        if(access_ready)access_request("list",NULL);else access_connect();return;
    }
    if(id==AC_SELECT){access_selection();return;}
    if(id==AC_APPROVE || id==AC_DENY || id==AC_REVOKE || id==AC_FORGET){
        row=id==AC_APPROVE || id==AC_DENY?access_selected("pending",access_pending_list):access_selected("clients",access_client_list);
        if(!row){access_note_set("Select a request or client first.");return;}
        access_request(id==AC_APPROVE?"approve":id==AC_DENY?"deny":id==AC_REVOKE?"revoke":"forget",row);return;
    }
    if (id == AC_SAVE || id == AC_USE)
    {
        s = value(access_enabled, MUIA_Cycle_Active) ? "1" : "0";
        mkdir_safe(APP_ENV);
        if (id == AC_SAVE && !write_preference(APP_CONFIG, "mcp-enabled", s, 8))
            ok = 0;
        if (!write_preference(APP_ENV, "mcp-enabled", s, 8))
            ok = 0;
        if (!ok)
        {
            message("Cannot save MCP access setting. Check free space/protection.");
            return;
        }
        message(*s == '1' ? "Amiga MCP tools enabled." : "Amiga MCP tools disabled.");
    }
    access_close();access_buttons();arm_timer();
    set(access_window, MUIA_Window_Open, FALSE);
}
