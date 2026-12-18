/* One task owns the source, instruction and job lock. Each chat owns its
 * transcript, Tiny memory, usage summary and resumable provider sessions. */
enum { CHAT_CHANGE=7020,CHAT_NEXT,COMPARE_OPEN,COMPARE_SELECT,COMPARE_KEEP,COMPARE_USE,COMPARE_CLOSE };
static unsigned chat_slot=1;
static Object *chat_picker;
static const char *chat_choices[]={"Chat 1","Chat 2","Chat 3","Chat 4",NULL};
static void chat_display(unsigned slot)
{
    char path[PATH_SIZE];
    chat_slot=slot;
    SetAttrs(chat_picker,MUIA_NoNotify,TRUE,MUIA_Cycle_Active,slot?slot-1:0,TAG_DONE);
    if(!chat_file(path,sizeof(path),current,slot,"transcript.txt")){
        activity_clear(&activity);
        set(transcript,MUIA_TextEditor_Contents,"Cannot read conversation. Select another chat to repair the selection.");
        return;
    }
    content(transcript,path,"Enter task instructions and press Shift F1 to start.\n"
        "Chats share task files. Create a child agent for independent edits.");
}
