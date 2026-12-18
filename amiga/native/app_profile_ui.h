/* UI profiles and explicit, revision-checked settings exchange via A314.
 * Only a local snapshot is read here. Pi work runs in TermicAgent. */
#include "settings_exchange.h"
enum {AP_OPEN=7900,AP_CHOOSE,AP_NEXT,AP_SCOPE,AP_FETCH,AP_APPLY,AP_PUBLISH,AP_CLOSE};
static Object *ap_window,*ap_list,*ap_name,*ap_scope,*ap_status,*ap_notice,*ap_next,*ap_apply;
static const char *ap_choices[]={"Layout and colours","Keyboard shortcuts",NULL};
static char ap_revision[41];
static const char *ap_kind(void){return value(ap_scope,MUIA_Cycle_Active)?"keys":"layout";}
static void ap_info(const char *s){set(ap_notice,MUIA_Text_Contents,s);}

static void ap_profiles(void)
{
    char (*paths)[PATH_SIZE]=calloc(MAX_ITEMS,sizeof(*paths)),id[APP_ID_SIZE];
    int count=0,i;
    DoMethod(ap_list,MUIM_List_Clear);
    DoMethod(ap_list,MUIM_List_InsertSingle,"default",MUIV_List_Insert_Bottom);
    if(!paths)return;
    if(exists(APP_PROFILES))scan_drawers(APP_PROFILES,paths,&count);
    for(i=0;i<count;i++)
        if(app_id(id,FilePart(paths[i])) && strcmp(id,"default"))
            DoMethod(ap_list,MUIM_List_InsertSingle,id,MUIV_List_Insert_Bottom);
    free(paths);
}
static void ap_show_next(const char *name)
{
    char text[90];
    snprintf(text,sizeof(text),"Active: %s    Next: %s",APP_ID,name);
    set(ap_next,MUIA_Text_Contents,text);
    set(ap_name,MUIA_String_Contents,name);
}
static int ap_build(void)
{
    ap_window=MUI_NewObject(MUIC_Window,MUIA_Window_Title,"Termic: Application profiles",
        MUIA_Window_ID,MAKE_ID('T','A','P','F'),MUIA_Window_Width,420,MUIA_Window_Height,310,
        WindowContents,VGroup,
          Child,ap_next=elastic_label(""),
          Child,list(&ap_list),
          Child,HGroup,Child,ap_name=entry(APP_ID_SIZE),Child,button("Use next launch",AP_NEXT),End,
          Child,VGroup,GroupFrameT("Sync active profile with Pi"),
            Child,ap_scope=cycle(ap_choices),
            Child,ap_status=elastic_label(""),
            Child,HGroup,Child,button("Fetch",AP_FETCH),Child,ap_apply=button("Apply",AP_APPLY),
              Child,button("Publish",AP_PUBLISH),End,
          End,
          Child,HGroup,Child,ap_notice=elastic_label(""),Child,button("Close",AP_CLOSE),End,
        End,TAG_DONE);
    if(!ap_window)return 0;
    DoMethod(app,OM_ADDMEMBER,ap_window);
    notify(ap_window,MUIA_Window_CloseRequest,TRUE,AP_CLOSE);
    notify(ap_window,MUIA_Window_InputEvent,(ULONG)"-repeat esc",AP_CLOSE);
    notify(ap_list,MUIA_List_Active,MUIV_EveryTime,AP_CHOOSE);
    notify(ap_scope,MUIA_Cycle_Active,MUIV_EveryTime,AP_SCOPE);
    set(ap_name,MUIA_ShortHelp,"Select a profile or type a new name. Start with a letter. Up to 20 letters, digits, - or _.");
    set(ap_apply,MUIA_ShortHelp,"Replace local settings with the reviewed Pi copy. The previous saved file is retained as .bak.");
    return 1;
}
static char *ap_wire(const char *scope,int publish)
{
    char basefile[180],data[2048],*base=NULL,*wire=NULL;
    cJSON *options,*root=cJSON_CreateObject(),*payload=NULL;
    if(!root)return NULL;
    options=cJSON_AddObjectToObject(root,"options");
    if(!options)goto done;
    if(publish){
        ui_sync_path(basefile,scope,0);
        base=read_text(basefile,40);
        if((base && !ui_revision(base)) || (!base && exists(basefile)))goto done;
        if(!strcmp(scope,"layout")){
            if(layout_unrecognized)goto done;
            panels_measure();panel_format(data,&panels);
            payload=cJSON_CreateString(data);
        }else{
            if(!shortcut_ready || !shortcut_encode(shortcut_map,data,sizeof(data)))goto done;
            payload=cJSON_Parse(data);
        }
    }else payload=cJSON_CreateNull();
    if(!payload || !cJSON_AddItemToObject(options,"data",payload)){cJSON_Delete(payload);goto done;}
    if(cJSON_AddStringToObject(root,"action","settings") &&
       cJSON_AddStringToObject(options,"operation",publish?"publish":"fetch") &&
       cJSON_AddStringToObject(options,"profile",APP_ID) &&
       cJSON_AddStringToObject(options,"scope",scope) &&
       cJSON_AddStringToObject(options,"base",base?base:""))wire=cJSON_PrintUnformatted(root);
done:
    cJSON_Delete(root);free(base);return wire;
}
static void ap_review(int apply)
{
    const char *scope=ap_kind(),*revision;
    char path[180],summary[128],canonical[2048],*raw;
    int keys=!strcmp(scope,"keys"),i,changed=0;
    struct PanelPrefs incoming;
    struct ShortcutBinding bindings[SHORTCUT_COUNT];
    cJSON *receipt,*data;
    ui_sync_path(path,scope,1);raw=read_text(path,SETTINGS_LIMIT);
    receipt=ui_receipt(raw,scope);free(raw);
    set(ap_apply,MUIA_Disabled,TRUE);
    if(!receipt){
        set(ap_status,MUIA_Text_Contents,exists(path)?"Invalid copy. Fetch again.":"Fetch to review a Pi copy.");
        *ap_revision=0;return;
    }
    revision=ui_field(receipt,"revision");
    data=cJSON_GetObjectItemCaseSensitive(receipt,"data");
    if(keys){
        raw=cJSON_PrintUnformatted(data);
        i=raw && shortcut_decode(raw,bindings);free(raw);
        if(!i || !shortcut_encode(bindings,canonical,sizeof(canonical)))goto invalid;
        for(i=0;i<SHORTCUT_COUNT;i++)
            if(bindings[i].code!=shortcut_map[i].code || bindings[i].mods!=shortcut_map[i].mods)changed++;
        snprintf(summary,sizeof(summary),"Pi %.7s   %d shortcut changes",revision,changed);
    }else{
        if(!cJSON_IsString(data) || !panel_parse(&incoming,data->valuestring))goto invalid;
        panel_format(canonical,&incoming);
        if(strcmp(canonical,data->valuestring))goto invalid;
        snprintf(summary,sizeof(summary),"Pi %.7s   %s, %s",revision,
            setup_modes[!incoming.left*2+!incoming.right],incoming.light?"light":"dark");
    }
    set(ap_status,MUIA_Text_Contents,summary);
    set(ap_apply,MUIA_Disabled,FALSE);
    if(!apply || strcmp(ap_revision,revision)){
        strcpy(ap_revision,revision);
        if(apply)ap_info("Copy changed. Review before applying.");
        goto done;
    }
    if((keys && keymap_window && value(keymap_window,MUIA_Window_Open)) ||
       (!keys && setup_window && value(setup_window,MUIA_Window_Open))){
        ap_info("Close the other settings window first.");goto done;
    }
    if(!save_text(keys?KEYMAP_FILE:PANEL_FILE,canonical,keys?2048:96)){
        ap_info("Save failed. Local settings unchanged.");goto done;
    }
    if(keys){
        memcpy(shortcut_map,bindings,sizeof(bindings));shortcut_ready=1;shortcut_reference_refresh();
    }else{
        panels=incoming;strcpy(saved_layout,canonical);layout_unrecognized=0;panels_apply();
    }
    ui_sync_path(path,scope,0);
    if(!save_text(path,revision,40)){ap_info("Applied. Retry to record the revision.");goto done;}
    ui_sync_path(path,scope,1);DeleteFile((STRPTR)path);
    set(ap_apply,MUIA_Disabled,TRUE);
    ap_info(keys?"Shortcuts applied.":"Layout applied. Reopen for colours.");
    goto done;
invalid:
    *ap_revision=0;set(ap_status,MUIA_Text_Contents,"Unsupported settings. Fetch again.");
done:
    cJSON_Delete(receipt);
}
static void ap_event(int id)
{
    char path[PATH_SIZE],name[APP_ID_SIZE],*item=NULL,*wire;
    int row;
    if(id==AP_OPEN){
        if(!ap_window && !ap_build()){message("Cannot create Application profiles.");return;}
        ap_profiles();
        item=read_text(APP_START_FILE,APP_ID_SIZE);
        if(item)item[strcspn(item,"\r\n")]=0;
        ap_show_next(item && app_id(name,item)?name:"default");free(item);
        ap_info("Select a profile or type a new name.");
        ap_review(0);set(ap_window,MUIA_Window_Open,TRUE);return;
    }
    if(!ap_window || !value(ap_window,MUIA_Window_Open))return;
    if(id==AP_CLOSE){set(ap_window,MUIA_Window_Open,FALSE);return;}
    if(id==AP_CHOOSE){
        row=value(ap_list,MUIA_List_Active);
        if(row>=0)DoMethod(ap_list,MUIM_List_GetEntry,row,&item);
        if(item)set(ap_name,MUIA_String_Contents,item);
        return;
    }
    if(id==AP_NEXT){
        if(!app_id(name,(char *)value(ap_name,MUIA_String_Contents))){
            ap_info("Start with a letter. Use A-Z, 0-9, - or _.");return;
        }
        if(!save_text(APP_START_FILE,name,APP_ID_SIZE)){ap_info("Cannot save next profile.");return;}
        ap_show_next(name);ap_info("Quit and reopen to switch profiles.");return;
    }
    if(id==AP_SCOPE || id==AP_APPLY){ap_review(id==AP_APPLY);return;}
    if(id!=AP_FETCH && id!=AP_PUBLISH)return;
    if(!*current || any_jobs() || busy(current)){ap_info("Choose an idle task and wait for jobs.");return;}
    wire=ap_wire(ap_kind(),id==AP_PUBLISH);
    if(!wire){ap_info("Check local settings and revision.");return;}
    join(path,current,".pi-request");
    if(save_text(path,wire,SETTINGS_LIMIT)){
        set(ap_window,MUIA_Window_Open,FALSE);launch("--pi-job",2);
    }else ap_info("Cannot write the Pi request.");
    free(wire);
}
