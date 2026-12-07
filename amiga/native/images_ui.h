#include "agent_images.h"
enum {IM_OPEN=5900,IM_ADD,IM_REMOVE,IM_CLOSE};
static Object *images_window,*images_list,*images_note;
static char images_root[PATH_SIZE];
static void images_refresh(void)
{
    cJSON *list=attachments_load(images_root),*item;DoMethod(images_list,MUIM_List_Clear);
    if(!list){set(images_note,MUIA_Text_Contents,"Image list is unreadable; existing attachments preserved.");return;}
    cJSON_ArrayForEach(item,list)DoMethod(images_list,MUIM_List_InsertSingle,item->valuestring,MUIV_List_Insert_Bottom);
    cJSON_Delete(list);
}
static int images_add_path(cJSON *items,const char *source)
{
    struct AgentImage info;unsigned char *data;FILE *f;int slot,ok=0;
    char path[512],name[32],relative[64],*text;
    if(strcmp(current,images_root) || busy(images_root) || cJSON_GetArraySize(items)>=2)return 0;
            data=attachment_read(source,&info);
            if(data) {
                attachment_path(path,images_root,".attachments");
                if(mkdir_safe(path))for(slot=1;slot<10000;slot++) {
                    sprintf(name,"image-%04d.%s",slot,info.png?"png":"jpg");sprintf(relative,".attachments/%s",name);
                    attachment_path(path,images_root,relative);if(exists(path))continue;
                    f=fopen(path,"wb");if(!f)break;ok=fwrite(data,1,info.size,f)==info.size;if(fclose(f))ok=0;
                    if(ok) {
                        char destination[512];cJSON *item=cJSON_CreateString(name);strcpy(destination,path);
                        if(!item){DeleteFile((STRPTR)destination);free(data);return 0;}
                        cJSON_AddItemToArray(items,item);
                        text=cJSON_PrintUnformatted(items);attachment_path(path,images_root,".agent-images.json");
                        ok=text && save_text(path,text,1024);free(text);if(!ok)DeleteFile((STRPTR)destination);
                    } else DeleteFile((STRPTR)path);
                    break;
                }
                free(data);
            }
    return ok;
}
static void images_event(ULONG id)
{
    cJSON *items;char path[512],name[32],relative[64],*text;int index,ok=0,retained=0;
    if(id==IM_CLOSE){set(images_window,MUIA_Window_Open,FALSE);return;}
    if(id==IM_OPEN) {
        if(!save_current())return;
        if(!images_window) {
            images_window=ResponsiveWindowObject,MUIA_Window_Title,"Termic: Task images",MUIA_Window_ID,MAKE_ID('T','I','M','G'),
            MUIA_Window_Width,560,MUIA_Window_Height,300,WindowContents,VGroup,
            Child,label("Images for the next Codex or Claude turn"),Child,list(&images_list),
            Child,label("Up to 2 PNG/JPEG images, 512 KiB each, 4 million pixels.\nCopies stay with this task; originals are unchanged.\nImages are sent on each turn until removed. Tiny/Cursor/API do not accept them."),
            Child,images_note=label(""),Child,HGroup,Child,button("Add image...",IM_ADD),Child,button("Remove",IM_REMOVE),
            Child,button("Close",IM_CLOSE),End,End,End;
            if(!images_window)return;DoMethod(app,OM_ADDMEMBER,images_window);notify(images_window,MUIA_Window_CloseRequest,TRUE,IM_CLOSE);
        }
        strcpy(images_root,current);set(images_note,MUIA_Text_Contents,current);images_refresh();set(images_window,MUIA_Window_Open,TRUE);return;
    }
    if(strcmp(current,images_root) || busy(images_root)){set(images_note,MUIA_Text_Contents,"Return to this idle task before changing its images.");return;}
    items=attachments_load(images_root);if(!items){images_refresh();return;}
    if(id==IM_REMOVE) {
        index=value(images_list,MUIA_List_Active);
        if(index>=0 && index<cJSON_GetArraySize(items)) {
            strcpy(name,cJSON_GetArrayItem(items,index)->valuestring);cJSON_DeleteItemFromArray(items,index);
            text=cJSON_PrintUnformatted(items);attachment_path(path,images_root,".agent-images.json");
            ok=text && save_text(path,text,1024);free(text);
            if(ok){sprintf(relative,".attachments/%s",name);attachment_path(path,images_root,relative);retained=DeleteFile((STRPTR)path)==0;}
        }
    } else if(id==IM_ADD && cJSON_GetArraySize(items)<2 && AslBase) {
        struct FileRequester *request=AllocAslRequestTags(ASL_FileRequest,ASLFR_TitleText,"Attach a PNG or JPEG",TAG_DONE);
        if(request && AslRequestTags(request,TAG_DONE) && !busy(images_root)) {
            if(attachment_path(path,request->fr_Drawer,request->fr_File))ok=images_add_path(items,path);
        }
        if(request)FreeAslRequest(request);
    }
    cJSON_Delete(items);images_refresh();set(images_note,MUIA_Text_Contents,retained?"Removed from this task; an unused image copy remains on disk.":ok?"Task images updated.":"No change. Check format, size, free space and the two-image limit.");
}
