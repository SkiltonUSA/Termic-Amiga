enum { CR_CLOSE=5201,CR_SELECT,CR_ACCEPT,CR_REVERT,CR_REFRESH,CR_MODE,CR_HUNK,CR_ACCEPT_HUNK,CR_REVERT_HUNK,CR_COMMENT };
static Object *change_window,*change_files,*change_note,*change_mode,*change_hunks,*change_comment;
static struct ReviewHunk change_blocks[REVIEW_HUNKS];
static int change_block_count;
static const char *change_modes[]={"Unified diff","Before / after",NULL};
static struct ChangeReview change_set;
static char change_root[PATH_SIZE];
/* Source bytes are sanitized before adding our own TextEditor colour escapes. */
static char *change_colours(const char *text,int unified)
{
 size_t n=strlen(text);const char *p=text;char *out=malloc((n+1)*12),*w=out;
 if(!out)return NULL;
 while(*p) {
  const char *colour="E6EDF3";
  if(unified) {
   if(!strncmp(p,"--- ",4) || !strncmp(p,"+++ ",4) || !strncmp(p,"@@ ",3))colour="79C8FF";
   else if(*p=='+')colour="8FE3A4";
   else if(*p=='-')colour="FF7B8B";
  }
  memcpy(w,"\33P[",3);w+=3;memcpy(w,colour,6);w+=6;*w++=']';
  while(*p && *p!='\n') {*w++=(unsigned char)*p<32 && *p!='\t' && *p!='\r'?'?':*p;++p;}
  if(*p)*w++=*p++;
 }
 *w=0;return out;
}
static void change_show(void)
{
 int n=value(change_files,MUIA_List_Active),coarse=0,unified=value(change_mode,MUIA_Cycle_Active)==0;
 int block=value(change_hunks,MUIA_List_Active);
 char *preview=block>=0 && block<change_block_count?review_hunk_preview(change_root,n,change_blocks+block):
     unified?review_diff_preview(change_root,n,&coarse):review_preview(change_root,n);
 if(preview) {
  char *coloured=change_colours(preview,unified);
  if(coloured){set(change_text,MUIA_TextEditor_Contents,coloured);free(coloured);}
  else set(change_text,MUIA_TextEditor_Contents,"Not enough memory for review display.");
  free(preview);
  set(change_note,MUIA_Text_Contents,coarse?
   "Large change: replacement alignment. All lines retained; green + added, red - removed.":
   unified?"Green + added; red - removed. Select a change for individual review.":
   "Original and generated contents. Accept/Revert applies to the whole file.");
 } else if(n>=0) {
  set(change_text,MUIA_TextEditor_Contents,"");
  set(change_note,MUIA_Text_Contents,"Cannot read review snapshots. Nothing has been accepted or reverted.");
 }
}
static void change_select(void)
{
 int i,coarse,n=value(change_files,MUIA_List_Active);char row[100];
 DoMethod(change_hunks,MUIM_List_Clear);
 change_block_count=review_hunks(change_root,n,change_blocks,REVIEW_HUNKS,&coarse);
 for(i=0;i<change_block_count;i++) {
  snprintf(row,sizeof(row),"Change %d: -%u,%u +%u,%u",i+1,change_blocks[i].a_line,change_blocks[i].a_count,change_blocks[i].b_line,change_blocks[i].b_count);
  DoMethod(change_hunks,MUIM_List_InsertSingle,row,MUIV_List_Insert_Bottom);
 }
 set(change_hunks,MUIA_List_Active,MUIV_List_Active_Off);change_show();
 if(change_block_count==-2)set(change_note,MUIA_Text_Contents,"More than 128 changes; use whole-file review.");
}
static void change_refresh(void)
{
    int i;
    DoMethod(change_hunks,MUIM_List_Clear);change_block_count=0;
    DoMethod(change_files,MUIM_List_Clear);
    if(!review_load(&change_set,change_root)) {
        set(change_note,MUIA_Text_Contents,"Review journal is unreadable. Restore .review.json.bak before continuing.");return;
    }
    for(i=0;i<change_set.count;i++)DoMethod(change_files,MUIM_List_InsertSingle,change_set.entries[i].name,MUIV_List_Insert_Bottom);
    set(change_text,MUIA_TextEditor_Contents,"");
    set(change_note,MUIA_Text_Contents,change_set.count?
        "Select a file. Revert restores its original contents; later edits are protected.":"No pending edits from agent file tools in this task.");
    set(change_files,MUIA_List_Active,change_set.count?0:MUIV_List_Active_Off);
}
static void change_open(void)
{
    if(!save_current())return;
    strcpy(change_root,current);set(change_window,MUIA_Window_Open,TRUE);change_refresh();
}
static int change_build_window(void)
{
    change_window=ResponsiveWindowObject,MUIA_Window_Title,"Termic: Review agent changes",
        MUIA_Window_ID,MAKE_ID('T','C','H','G'),MUIA_Window_Width,900,MUIA_Window_Height,500,
        WindowContents,VGroup,Child,HGroup,Child,label("View"),
        Child,change_mode=CycleObject,MUIA_Cycle_Entries,change_modes,End,End,
        Child,change_note=label("Select a file"),Child,HGroup,
        Child,VGroup,MUIA_Weight,30,Child,list(&change_files),Child,list(&change_hunks),End,
        Child,VGroup,MUIA_Weight,75,Child,editor(&change_text,1),End,End,
        Child,HGroup,Child,button("Accept change",CR_ACCEPT_HUNK),Child,button("Revert change",CR_REVERT_HUNK),End,
        Child,HGroup,Child,change_comment=entry(512),Child,button("Add to task",CR_COMMENT),End,
        Child,HGroup,Child,button("Accept file",CR_ACCEPT),Child,button("Revert file",CR_REVERT),
        Child,button("Refresh",CR_REFRESH),Child,HVSpace,Child,button("Close",CR_CLOSE),End,End,End;
    if(!change_window)return 0;
    set(change_text,MUIA_TextEditor_Pen,0xffe6edf3UL);
    DoMethod(app,OM_ADDMEMBER,change_window);
    notify(change_window,MUIA_Window_CloseRequest,TRUE,CR_CLOSE);
    notify(change_files,MUIA_List_Active,MUIV_EveryTime,CR_SELECT);
    notify(change_mode,MUIA_Cycle_Active,MUIV_EveryTime,CR_MODE);
    notify(change_hunks,MUIA_List_Active,MUIV_EveryTime,CR_HUNK);
    set(change_comment,MUIA_ShortHelp,"Comment on the selected change. Add to task appends it to task instructions without starting an agent.");return 1;
}
static void change_event(ULONG id)
{
    int n,block;
    switch(id) {
    case CR_OPEN:change_open();break;
    case CR_CLOSE:set(change_window,MUIA_Window_Open,FALSE);break;
    case CR_REFRESH:change_refresh();break;
    case CR_SELECT:change_select();break;
    case CR_MODE:set(change_hunks,MUIA_List_Active,MUIV_List_Active_Off);change_show();break;
    case CR_HUNK:change_show();break;
    case CR_COMMENT:
        n=value(change_files,MUIA_List_Active);block=value(change_hunks,MUIA_List_Active);
        if(n<0 || n>=change_set.count || block<0 || block>=change_block_count)break;
        if(strcmp(change_root,current) || busy(current) || !save_current()) {
            set(change_note,MUIA_Text_Contents,"Return to this idle task before adding a comment.");break;
        }
        {char path[PATH_SIZE],*old,*added;const char *note=(char *)value(change_comment,MUIA_String_Contents);
         if(!note || !*note)break;
         join(path,current,"task.txt");old=read_text(path,8192);
         if(!old){set(change_note,MUIA_Text_Contents,"Cannot read task instructions.");break;}
         added=malloc(strlen(old)+strlen(note)+300);
         if(added) {
             sprintf(added,"%s\n\nReview %s, generated line %u:\n%s\n",old,change_set.entries[n].name,change_blocks[block].b_line,note);
             if(save_text(path,added,8192)) {content(prompt,path,"");set(change_comment,MUIA_String_Contents,"");
                 set(change_note,MUIA_Text_Contents,"Comment added to task instructions. Start the agent when ready.");}
             else set(change_note,MUIA_Text_Contents,"Comment not saved: task limit or storage failure.");
             free(added);
         }
         free(old);}
        break;
    case CR_ACCEPT:case CR_REVERT:case CR_ACCEPT_HUNK:case CR_REVERT_HUNK:
        n=value(change_files,MUIA_List_Active);
        if(n<0 || n>=change_set.count)break;
        block=value(change_hunks,MUIA_List_Active);
        if((id==CR_ACCEPT_HUNK || id==CR_REVERT_HUNK) && (block<0 || block>=change_block_count))break;
        if(busy(change_root) || !save_current()) {
            set(change_note,MUIA_Text_Contents,"Finish or remove queued/running work before reviewing files.");break;
        }
        if(id==CR_REVERT || id==CR_REVERT_HUNK) {
            char *args[1];args[0]=change_set.entries[n].name;
            if(!__termic_mui_request(MUIMasterBase,app,change_window,0,"Revert agent edit","_Revert|_Cancel",
                id==CR_REVERT_HUNK?"Revert the selected change in %s?\nOther changes are retained.":
                "Restore the original contents of %s?\nThe generated version is retained in a .bak file.",args))break;
        }
        if(!(id==CR_ACCEPT_HUNK || id==CR_REVERT_HUNK?
             review_resolve_hunk(change_root,n,change_blocks+block,id==CR_REVERT_HUNK):
             review_resolve(change_root,n,id==CR_REVERT))) {
            set(change_note,MUIA_Text_Contents,"File changed since the agent edit, or storage failed. Nothing will overwrite a later edit.");break;
        }
        change_refresh();
        if(!strcmp(change_root,current)) {
            char p[PATH_SIZE];refresh_files();
            if(*opened){join(p,current,opened);content(source,p,"");}
        }
        break;
    }
}
