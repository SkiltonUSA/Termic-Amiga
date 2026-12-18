/* Studio313, Dominic Skilton - 2026-12-08
 * - Select Pi-side staging, revision and GitHub review operations.
 * - Keep Git and HTTPS off the Workbench event loop, which has enough hobbies.
 * Licence: AGPL-3.0-or-later; see LICENSE. */
static Object *git_review_window,*git_review_operation,*git_review_path,*git_review_from,*git_review_to,
 *git_review_number,*git_review_title,*git_review_note;
static const char *git_review_names[]={"Changes / staged diff","Prepare Amiga edits on Pi","Stage file","Unstage file",
 "Stage hunk","Unstage hunk","Commit staged files","History (last 40)","Compare revisions",
 "Unresolved conflicts","Resolve file using ours","Resolve file using theirs",
 "Open GitHub issues","Open GitHub pull requests","Issue details / comments","PR checks / reviews",NULL};
static const char *git_review_actions[]={"changes","prepare","stage","unstage","stage-hunk","unstage-hunk","commit-staged",
 "history","compare","conflicts","resolve-ours","resolve-theirs","issues","pulls","issue","pull-review"};
/* The Pi splits diffs. MUI only formats the last successful query for this task. */
static Object *git_results,*gr_fields,*gr_file,*gr_compare,*gr_number,*gr_title,*gr_patch,*gr_draft,*gr_use;
static void gr_layout(void)
{
 int n=value(git_review_operation,MUIA_Cycle_Active);
 DoMethod(gr_fields,MUIM_Group_InitChange);
 set(gr_file,MUIA_ShowMe,(n>=2 && n<=5) || n==10 || n==11);
 set(gr_compare,MUIA_ShowMe,n==8);
 set(gr_number,MUIA_ShowMe,n==14 || n==15);
 set(gr_title,MUIA_ShowMe,n==6);
 set(gr_patch,MUIA_ShowMe,n==4 || n==5);
 DoMethod(gr_fields,MUIM_Group_ExitChange);
}
static char gr_root[PATH_SIZE];
static cJSON *git_snapshot;
static void git_task_draft(const char *repository,const char *kind,int number,const char *title);
static const char *gr_field(cJSON *object,const char *key)
{
 const char *s=cJSON_GetStringValue(cJSON_GetObjectItem(object,key));
 return s?s:"";
}
static void gr_controls(void)
{
 int k=value(git_results,MUIA_List_Active);
 cJSON *row=cJSON_GetArrayItem(cJSON_GetObjectItem(git_snapshot,"rows"),k);
 const char *kind=gr_field(row,"kind");
 set(gr_draft,MUIA_Disabled,strcmp(kind,"issue") && strcmp(kind,"pr"));
 set(gr_use,MUIA_Disabled,!row);
}
static void gr_close(void)
{
 set(git_review_window,MUIA_Window_Open,FALSE);
 cJSON_Delete(git_snapshot);git_snapshot=NULL;
}
static int gr_matches(cJSON *config)
{
 return *gr_field(config,"repository") && *gr_field(config,"branch") &&
  !strcmp(gr_field(config,"repository"),gr_field(git_snapshot,"repository")) &&
  !strcmp(gr_field(config,"branch"),gr_field(git_snapshot,"branch"));
}
static void gr_load(void)
{
 char path[PATH_SIZE],*raw;const char *label;cJSON *row,*config,*rows;
 cJSON_Delete(git_snapshot);git_snapshot=NULL;
 DoMethod(git_results,MUIM_List_Clear);
 join(path,current,".host-git-review");raw=read_text(path,160000);
 if(!raw)return;
 git_snapshot=cJSON_Parse(raw);free(raw);
 join(path,current,".host-git.json");raw=read_text(path,8192);
 config=raw?cJSON_Parse(raw):NULL;free(raw);
 rows=cJSON_GetObjectItem(git_snapshot,"rows");
 if(gr_matches(config) && cJSON_IsArray(rows) && cJSON_GetArraySize(rows)<=64){
  set(git_results,MUIA_List_Quiet,TRUE);
  cJSON_ArrayForEach(row,rows){
   label=gr_field(row,"label");
   if(!*label || strlen(label)>300 || strpbrk(label,"\r\n\033"))break;
   DoMethod(git_results,MUIM_List_InsertSingle,label,MUIV_List_Insert_Bottom);
  }
  set(git_results,MUIA_List_Quiet,FALSE);
  set(git_review_note,MUIA_Text_Contents,value(git_results,MUIA_List_Entries)?
   "Last results. Select a row to prepare an action, then review before running.":
   "No selectable results. Check Activity for the full output.");
 } else {cJSON_Delete(git_snapshot);git_snapshot=NULL;}
 cJSON_Delete(config);
}
static void gr_choose(int draft)
{
 int k=value(git_results,MUIA_List_Active);
 cJSON *row=cJSON_GetArrayItem(cJSON_GetObjectItem(git_snapshot,"rows"),k),*number;
 const char *kind=gr_field(row,"kind"),*patch=gr_field(row,"patch");
 char digits[16];
 if(!row || k<0){set(git_review_note,MUIA_Text_Contents,"Select a result first.");return;}
 if(!strcmp(kind,"issue") || !strcmp(kind,"pr")){
  number=cJSON_GetObjectItem(row,"number");
  if(!cJSON_IsNumber(number) || number->valueint<1 || number->valueint>999999999)return;
  if(draft){
   git_task_draft(gr_field(git_snapshot,"repository"),kind,number->valueint,gr_field(row,"label"));
   return;
  }
  snprintf(digits,sizeof(digits),"%d",number->valueint);
  set(git_review_number,MUIA_String_Contents,digits);
  set(git_review_operation,MUIA_Cycle_Active,!strcmp(kind,"issue")?14:15);
 } else if(draft)set(git_review_note,MUIA_Text_Contents,"Choose a GitHub issue or pull request to draft a task.");
 else if((!strcmp(kind,"stage") || !strcmp(kind,"unstage")) && *patch && strlen(patch)<=4096 && !strchr(patch,27)){
  set(git_review_path,MUIA_String_Contents,gr_field(row,"path"));
  set(git_review_patch,MUIA_TextEditor_Contents,patch);
  set(git_review_operation,MUIA_Cycle_Active,!strcmp(kind,"stage")?4:5);
 }
}
static int git_review_build_window(void)
{
 Object *results;
 git_review_window=ResponsiveWindowObject,MUIA_Window_Title,"Termic: Git review",
  MUIA_Window_ID,MAKE_ID('T','G','R','V'),MUIA_Window_Width,720,MUIA_Window_Height,520,
  WindowContents,VGroup,Child,git_review_note=elastic_label("Run Changes, Issues or Pull requests, then reopen to select a result."),
  Child,mui_viewport(gr_fields=VGroup,Child,results=list(&git_results),
   Child,HGroup,Child,gr_use=button("Use selection",GR_PICK),Child,gr_draft=button("Draft task...",GR_TASK),End,
   Child,HGroup,Child,label("Operation"),Child,git_review_operation=cycle(git_review_names),End,
   Child,gr_file=HGroup,Child,label("Selected file"),Child,git_review_path=entry(181),End,
   Child,gr_compare=ColGroup(2),Child,label("From revision"),Child,git_review_from=entry(81),
   Child,label("To revision"),Child,git_review_to=entry(81),End,
   Child,gr_number=HGroup,Child,label("Issue / PR number"),Child,git_review_number=entry(11),End,
   Child,gr_title=HGroup,Child,label("Commit title"),Child,git_review_title=entry(201),End,
   Child,gr_patch=VGroup,MUIA_Weight,175,Child,label("Selected patch (4096 bytes)"),Child,editor(&git_review_patch,0),End,End),
  Child,HGroup,Child,button("Run selected",GR_RUN),Child,button("Close",GR_CLOSE),End,End,End;
 if(!git_review_window)return 0;DoMethod(app,OM_ADDMEMBER,git_review_window);
 notify(git_review_operation,MUIA_Cycle_Active,MUIV_EveryTime,GR_FIELDS);
 notify(git_results,MUIA_List_Active,MUIV_EveryTime,GR_SELECTION);
 notify(results,MUIA_Listview_DoubleClick,TRUE,GR_PICK);
 notify(git_review_window,MUIA_Window_CloseRequest,TRUE,GR_CLOSE);
 set(git_review_path,MUIA_ShortHelp,"One Pi repository-relative file. Prepare copies saved Amiga edits without staging or committing. Stage/Unstage affect only the Pi index.");
 set(git_review_from,MUIA_ShortHelp,"A branch, remote branch or commit ID, for example origin/main. Expressions such as HEAD~1 are not accepted.");
 set(git_review_patch,MUIA_ShortHelp,"Paste one complete text diff with its diff/---/+++ headers and selected hunks. Stale patches fail without changing the index.");
 return 1;
}
#ifndef TERMIC_GIT_REVIEW_SUBMIT
static int git_review_submit(const char *wire)
{
 char path[PATH_SIZE];join(path,current,".host-git-request");
 if(!save_text(path,wire,8192))return 0;
 launch("--host-git",0);return 1;
}
#define TERMIC_GIT_REVIEW_SUBMIT git_review_submit
#endif
static void git_review_event(ULONG id)
{
 char path[PATH_SIZE],*raw,*wire,*patch_text;const char *action,*number;int n;
 cJSON *config;
 if(id==GR_FIELDS){gr_layout();return;}
 if(id==GR_SELECTION){gr_controls();return;}
 if(id==GR_CLOSE){gr_close();return;}
 if(id==GR_OPEN){
  set(git_review_note,MUIA_Text_Contents,"Run Changes, Issues or Pull requests, then reopen to select a result.");
  if(strcmp(git_root,current) || !save_current())return;
  strcpy(gr_root,current);gr_load();
  set(git_review_operation,MUIA_Cycle_Active,0);
  set(git_review_number,MUIA_String_Contents,"");set(git_review_patch,MUIA_TextEditor_Contents,"");
  set(git_review_path,MUIA_String_Contents,"");set(git_review_title,MUIA_String_Contents,"");
  set(git_review_from,MUIA_String_Contents,"origin/main");set(git_review_to,MUIA_String_Contents,"HEAD");
  gr_layout();gr_controls();set(git_review_window,MUIA_Window_Open,TRUE);set(git_window,MUIA_Window_Open,FALSE);return;
 }
 if(strcmp(gr_root,current) || busy(current) || !save_current()){
  set(git_review_note,MUIA_Text_Contents,"Return to the idle task and reopen Git review.");return;
 }
 n=value(git_review_operation,MUIA_Cycle_Active);if(n<0 || n>=16)return;action=git_review_actions[n];
 join(path,current,".host-git.json");raw=read_text(path,8192);config=raw?cJSON_Parse(raw):NULL;free(raw);
 if(!cJSON_IsObject(config)){cJSON_Delete(config);set(git_review_note,MUIA_Text_Contents,"First save repository/branch settings with Worktree status in Git.");return;}
 if(git_snapshot && !gr_matches(config)){
  cJSON_Delete(config);set(git_review_note,MUIA_Text_Contents,"Repository changed. Close and reopen Git review.");return;
 }
 if(id==GR_PICK || id==GR_TASK){cJSON_Delete(config);gr_choose(id==GR_TASK);return;}
 if((n==6 || n==10 || n==11) && !__termic_mui_request(MUIMasterBase,app,git_review_window,0,"Confirm Pi change","_Apply|_Cancel",
  n==6?"Commit the currently staged Pi changes?\nUnstaged changes remain; nothing is pushed.":
  "Replace this conflicted Pi file with the selected side and stage it?\nThis overwrites its current conflict-resolution edits.",NULL)){cJSON_Delete(config);return;}
 patch_text=NULL;
 if(n==4 || n==5){
  patch_text=(char *)DoMethod(git_review_patch,MUIM_TextEditor_ExportText);
  if(!patch_text || !*patch_text || strlen(patch_text)>4096){
   if(patch_text)FreeVec(patch_text);cJSON_Delete(config);
   set(git_review_note,MUIA_Text_Contents,"Select or paste one complete patch up to 4096 bytes.");return;
  }
 }
#define GR_STRING(key,value) cJSON_DeleteItemFromObject(config,key);cJSON_AddStringToObject(config,key,value)
 GR_STRING("action",action);GR_STRING("path",(char *)value(git_review_path,MUIA_String_Contents));
 GR_STRING("from_ref",(char *)value(git_review_from,MUIA_String_Contents));GR_STRING("to_ref",(char *)value(git_review_to,MUIA_String_Contents));
 GR_STRING("title",(char *)value(git_review_title,MUIA_String_Contents));GR_STRING("patch",patch_text?patch_text:"");
#undef GR_STRING
 if(patch_text)FreeVec(patch_text);number=(char *)value(git_review_number,MUIA_String_Contents);
 if(n>=14){const char *p=number;while(*p>='0' && *p<='9')p++;if(!*number || *p || strlen(number)>9 || !atol(number)){cJSON_Delete(config);set(git_review_note,MUIA_Text_Contents,"Enter a positive issue / PR number.");return;}}
 cJSON_DeleteItemFromObject(config,"number");cJSON_AddNumberToObject(config,"number",atol(number));
 wire=cJSON_PrintUnformatted(config);cJSON_Delete(config);if(!wire)return;
 if(TERMIC_GIT_REVIEW_SUBMIT(wire))gr_close();
 else set(git_review_note,MUIA_Text_Contents,"Cannot save request (8192-byte JSON limit).");free(wire);
}
