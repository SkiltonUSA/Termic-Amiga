/* Studio313, Dominic Skilton | 17 December 2026 | AGPL-3.0-or-later
 * Browse the latest GitHub snapshot without polling the Pi.
 * Only a matching ordered member list may open a linked task. */
static Object *dash_window,*dash_list,*dash_kind,*dash_status,*dash_detail,*dash_git;
static cJSON *dash_snapshot,*dash_visible[RG_MAX*10];
static int dash_count;
static const char *dash_modes[]={"All items","Issues","Reviews","Failed checks",NULL};

static const char *dash_text(cJSON *row,const char *key)
{
    const char *s=cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(row,key));
    if(!s || strlen(s)>140)return "";
    /* A GitHub title is data. Keep MUI formatting escapes out of it. */
    for(;*s;s++)if(*s<32 || *s>126)return "";
    return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(row,key));
}
static int dashboard_member(void)
{
    int i=value(dash_list,MUIA_List_Active);
    if(i<0 || i>=dash_count)return -1;
    return cJSON_GetObjectItem(dash_visible[i],"member")->valueint;
}
static void dashboard_focus(void)
{
    int i=dashboard_member();
    const char *title=i<0?"Select an item to open the member's Git tools.":
        dash_text(dash_visible[value(dash_list,MUIA_List_Active)],"title");
    set(dash_git,MUIA_Disabled,i<0);
    set(dash_detail,MUIA_Text_Contents,title);
}
static void dashboard_filter(void)
{
    int mode=value(dash_kind,MUIA_Cycle_Active),issues=0,reviews=0,failed=0;
    char line[480],summary[160],prefix[160];cJSON *row;
    set(dash_list,MUIA_List_Quiet,TRUE);DoMethod(dash_list,MUIM_List_Clear);dash_count=0;
    cJSON_ArrayForEach(row,cJSON_GetObjectItem(dash_snapshot,"rows")){
        const char *kind=dash_text(row,"kind"),*ci=dash_text(row,"ci");
        cJSON *member=cJSON_GetObjectItem(row,"member"),*number=cJSON_GetObjectItem(row,"number");
        int pr=!strcmp(kind,"pr"),issue=!strcmp(kind,"issue"),bad=pr && !strcmp(ci,"Failed");
        if(!cJSON_IsNumber(member) || member->valueint<0 || member->valueint>=rg_data.count ||
           member->valuedouble!=member->valueint || ((pr || issue) && !cJSON_IsNumber(number)))continue;
        issues+=issue;reviews+=pr;failed+=bad;
        if((mode==1 && !issue) || (mode==2 && !pr) || (mode==3 && !bad))continue;
        if(pr)snprintf(prefix,sizeof(prefix),"Review #%d   CI %s   %s",number->valueint,ci,dash_text(row,"review"));
        else if(issue)snprintf(prefix,sizeof(prefix),"Issue #%d",number->valueint);
        else strcpy(prefix,"Status");
        snprintf(line,sizeof(line),"[%d]  %s   %s   %s",member->valueint+1,prefix,dash_text(row,"repo"),dash_text(row,"title"));
        dash_visible[dash_count++]=row;
        DoMethod(dash_list,MUIM_List_InsertSingle,line,MUIV_List_Insert_Bottom);
    }
    if(dash_snapshot){
        snprintf(summary,sizeof(summary),"%d issues   %d reviews   %d failed   %.16s UTC",
                 issues,reviews,failed,dash_text(dash_snapshot,"utc"));
        set(dash_status,MUIA_Text_Contents,summary);
    }else set(dash_status,MUIA_Text_Contents,"Refresh to load the group's GitHub activity.");
    set(dash_list,MUIA_List_Quiet,FALSE);
    set(dash_list,MUIA_List_Active,dash_count?0:MUIV_List_Active_Off);
    dashboard_focus();
}
static void dashboard_close(void)
{
    set(dash_window,MUIA_Window_Open,FALSE);set(rg_window,MUIA_Window_Sleep,FALSE);
    dash_count=0;cJSON_Delete(dash_snapshot);dash_snapshot=NULL;
}
static void dashboard_open(void)
{
    char path[PATH_SIZE],*wire,*raw;cJSON *request,*members,*snapshot;
    if(rg_data.count<2 || rg_index(&rg_data,current)<0){rg_notice("Link at least two tasks including this one.");return;}
    if(!dash_window){
        dash_window=MUI_NewObject(MUIC_Window,MUIA_Window_Title,"Termic: GitHub dashboard",
            MUIA_Window_ID,MAKE_ID('T','G','H','D'),MUIA_Window_Width,820,MUIA_Window_Height,380,
            WindowContents,VGroup,
                Child,dash_status=elastic_label(""),
                Child,dash_kind=cycle(dash_modes),Child,list(&dash_list),
                Child,dash_detail=elastic_label(""),
                Child,HGroup,Child,button("Refresh on Pi",RG_REFRESH),
                      Child,dash_git=button("Member Git",RG_DETAILS),Child,button("Back",RG_BACK),End,
            End,TAG_DONE);
        if(!dash_window){rg_notice("Cannot open GitHub dashboard.");return;}
        DoMethod(app,OM_ADDMEMBER,dash_window);
        notify(dash_window,MUIA_Window_CloseRequest,TRUE,RG_BACK);
        notify(dash_window,MUIA_Window_InputEvent,(ULONG)"-repeat esc",RG_BACK);
        notify(dash_kind,MUIA_Cycle_Active,MUIV_EveryTime,RG_FILTER);
        notify(dash_list,MUIA_List_Active,MUIV_EveryTime,RG_ROW);
        set(dash_status,MUIA_ShortHelp,"Up to five open issues and five reviews per member. Refresh saves the group.");
    }
    join(path,current,".group-review");
    raw=read_text(path,65536);snapshot=raw?cJSON_ParseWithOpts(raw,NULL,1):NULL;free(raw);
    if(snapshot){
        wire=rg_request(RG_REFRESH,"");request=wire?cJSON_Parse(wire):NULL;free(wire);
        members=cJSON_GetObjectItem(cJSON_GetObjectItem(request,"options"),"members");
        if(cJSON_IsArray(members) && cJSON_Compare(members,cJSON_GetObjectItem(snapshot,"members"),1) &&
           cJSON_IsArray(cJSON_GetObjectItem(snapshot,"rows")) &&
           cJSON_GetArraySize(cJSON_GetObjectItem(snapshot,"rows"))<=RG_MAX*10)dash_snapshot=snapshot;
        else cJSON_Delete(snapshot);
        cJSON_Delete(request);
    }
    SetAttrs(dash_kind,MUIA_NoNotify,TRUE,MUIA_Cycle_Active,0,TAG_DONE);
    dashboard_filter();set(rg_window,MUIA_Window_Sleep,TRUE);set(dash_window,MUIA_Window_Open,TRUE);
    if(!value(dash_window,MUIA_Window_Open))dashboard_close();
}
