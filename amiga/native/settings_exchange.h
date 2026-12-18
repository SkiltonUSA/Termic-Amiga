/* Sync only two explicit settings formats. Never walk a preference drawer. */
#ifndef TERMIC_SETTINGS_EXCHANGE_H
#define TERMIC_SETTINGS_EXCHANGE_H
#include "native.h"
#include "vendor/cJSON.h"
#include "workspace.h"
#define SETTINGS_LIMIT 4096
static inline int ui_revision(const char *s)
{return s && strlen(s)==40 && strspn(s,"0123456789abcdef")==40;}
static inline int ui_scope(const char *s)
{return s && (!strcmp(s,"layout") || !strcmp(s,"keys"));}
static inline void ui_sync_path(char *path,const char *scope,int pending)
{snprintf(path,180,"%s/sync-%s.%s",APP_CONFIG,scope,pending?"incoming":"base");}
static inline const char *ui_field(cJSON *root,const char *name)
{return cJSON_GetStringValue(cJSON_GetObjectItemCaseSensitive(root,name));}
static inline int ui_matches(cJSON *root,const char *scope)
{
    const char *profile=ui_field(root,"profile"),*kind=ui_field(root,"scope");
    return profile && !strcmp(profile,APP_ID) && ui_scope(scope) && kind && !strcmp(kind,scope);
}
static inline cJSON *ui_receipt(const char *body,const char *scope)
{
    cJSON *r=body?cJSON_ParseWithOpts(body,NULL,1):NULL;
    if(ui_matches(r,scope) && ui_revision(ui_field(r,"revision")) && cJSON_GetObjectItemCaseSensitive(r,"data"))return r;
    cJSON_Delete(r);return NULL;
}
/* A fetch cannot advance the local revision. Only an explicit Apply or
 * successful Publish permits the next write against that revision. */
static inline int ui_record(cJSON *options,const char *body)
{
    char path[180];int ok=0;
    const char *scope=ui_field(options,"scope"),*op=ui_field(options,"operation");
    cJSON *r;
    if(!op || !ui_matches(options,scope))return 0;
    r=ui_receipt(body,scope);if(!r)return 0;
    if(!strcmp(op,"publish")){
        ui_sync_path(path,scope,0);ok=save_text(path,ui_field(r,"revision"),40);
        if(ok){ui_sync_path(path,scope,1);remove(path);}
    }else if(!strcmp(op,"fetch")){
        ui_sync_path(path,scope,1);ok=save_text(path,body,SETTINGS_LIMIT);
    }
    cJSON_Delete(r);return ok;
}
#endif
