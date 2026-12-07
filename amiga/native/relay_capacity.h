/* Only a fresh advertisement enables parallel mailboxes. Old/offline proxies
 * retain the legacy single-request protocol; capability checks never launch. */
#ifndef TERMIC_RELAY_CAPACITY_H
#define TERMIC_RELAY_CAPACITY_H
#include "vendor/cJSON.h"
#include <dos/dos.h>
#include <proto/dos.h>
#ifndef TERMIC_RELAY_ROOT
#define TERMIC_RELAY_ROOT "Termic:Relay"
#endif
static int relay_capacity_file(const char *path)
{
    struct FileInfoBlock info;struct DateStamp now;BPTR lock;
    char *text;cJSON *root,*version,*slots;LONG days,ticks;int count=0;
    lock=Lock((STRPTR)path,ACCESS_READ);
    if(!lock)return 0;
    if(!Examine(lock,&info)){UnLock(lock);return 0;}UnLock(lock);
    DateStamp(&now);days=now.ds_Days-info.fib_Date.ds_Days;
    if(days<0 || days>1)return 0;
    ticks=((days*1440+now.ds_Minute-info.fib_Date.ds_Minute)*60*TICKS_PER_SECOND)+now.ds_Tick-info.fib_Date.ds_Tick;
    if(ticks<0 || ticks>30*TICKS_PER_SECOND)return 0;
    text=read_text(path,256);if(!text)return 0;
    root=cJSON_Parse(text);free(text);
    version=root?cJSON_GetObjectItem(root,"protocol"):NULL;
    slots=root?cJSON_GetObjectItem(root,"slots"):NULL;
    if(cJSON_IsNumber(version) && version->valuedouble==3 && cJSON_IsNumber(slots) &&
       slots->valuedouble==slots->valueint && slots->valueint>=1 && slots->valueint<=4)
        count=slots->valueint;
    cJSON_Delete(root);return count;
}
static int relay_capacity(void)
{
    int count=relay_capacity_file(TERMIC_RELAY_ROOT "/host.json");
    /* Publication retains the previous fresh record while replacing the main
       name. Never downgrade a new worker merely because it hit that rename. */
    if(!count)count=relay_capacity_file(TERMIC_RELAY_ROOT "/host.prev");
    return count?count:1;
}
#endif
