/* Bounded, byte-exact Pi source imports. All conflicts are checked before any
 * write; a durable journal retains original bytes and supports interrupted runs.
 * This file is also compiled by portable fault/recovery tests. */
#ifndef TERMIC_PI_TRANSFER_H
#define TERMIC_PI_TRANSFER_H
#include "native.h"
#include "workspace.h"
#include "vendor/cJSON.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <errno.h>
#if !defined(__VBCC__) && !defined(__AMIGA__)
#include <sys/stat.h>
#include <unistd.h>
#endif
#define PI_TRANSFER_LIMIT 1572864UL
static int pit_exists(const char *path)
{
#if defined(__VBCC__) || defined(__AMIGA__)
    BPTR l=Lock((STRPTR)path,ACCESS_READ);LONG error;
    if(l){UnLock(l);return 1;}error=IoErr();
    return error==ERROR_OBJECT_NOT_FOUND || error==ERROR_DIR_NOT_FOUND?0:-1;
#else
    struct stat st;if(!lstat(path,&st))return 1;return errno==ENOENT?0:-1;
#endif
}
static int pit_regular(const char *path)
{
#if defined(__VBCC__) || defined(__AMIGA__)
    char parent[512],*slash;const char *leaf;BPTR l;struct FileInfoBlock *f;int ok=0;
    if(strlen(path)>=sizeof(parent))return 0;strcpy(parent,path);slash=strrchr(parent,'/');
    if(slash){*slash=0;leaf=slash+1;}else{*parent=0;leaf=path;}
    l=Lock((STRPTR)parent,ACCESS_READ);if(!l)return 0;f=AllocDosObject(DOS_FIB,NULL);
    if(f && Examine(l,f))while(ExNext(l,f))if(workspace_name_equal(f->fib_FileName,leaf)) {
        ok=f->fib_DirEntryType==ST_FILE;break;
    }
    if(f)FreeDosObject(DOS_FIB,f);UnLock(l);return ok;
#else
    struct stat st;return !lstat(path,&st) && S_ISREG(st.st_mode);
#endif
}
static int pit_write(const char *path,const char *text,unsigned long limit)
{
    char sibling[512];int exists;
    exists=pit_exists(path);if(exists<0 || (exists && !pit_regular(path)))return 0;
    if(strlen(path)+5>=sizeof(sibling))return 0;
    sprintf(sibling,"%s.new",path);exists=pit_exists(sibling);
    if(exists<0 || (exists && !pit_regular(sibling)))return 0;
    sprintf(sibling,"%s.bak",path);exists=pit_exists(sibling);
    if(exists<0 || (exists && !pit_regular(sibling)))return 0;
    return save_text(path,text,limit);
}
static int pit_directory(const char *path,int create)
{
#if defined(__VBCC__) || defined(__AMIGA__)
    BPTR l;struct FileInfoBlock *f;int ok=0;
    l=Lock((STRPTR)path,ACCESS_READ);
    if(!l && create && IoErr()==ERROR_OBJECT_NOT_FOUND)l=CreateDir((STRPTR)path);
    if(!l)return 0;
    f=AllocDosObject(DOS_FIB,NULL);
    if(f){ok=Examine(l,f) && f->fib_DirEntryType==ST_USERDIR;FreeDosObject(DOS_FIB,f);}
    UnLock(l);return ok;
#else
    struct stat st;if(lstat(path,&st) && (!create || errno!=ENOENT || mkdir(path,0700)))return 0;
    return !lstat(path,&st) && S_ISDIR(st.st_mode);
#endif
}
static int pit_name(const char *name)
{
    const char *p,*start;char part[32];unsigned n,depth=0;
    if(!agent_source_name(name))return 0;
    start=name;
    for(p=name;;p++) {
        if(*p && !((*p>='A' && *p<='Z') || (*p>='a' && *p<='z') || (*p>='0' && *p<='9') || strchr("_./-",*p)))return 0;
        if(*p=='/' || !*p) {
            n=(unsigned)(p-start);if(!n || n>(*p?30:26) || ++depth>7 || *start=='.')return 0;
            memcpy(part,start,n);part[n]=0;
            if(workspace_name_equal(part,"Tasks") || workspace_name_equal(part,"Program"))return 0;
            if(!*p)break;start=p+1;
        }
    }
    return 1;
}
static int pit_path(const char *name,int create)
{
    char part[184];unsigned i;int missing=0;
    if(!pit_name(name))return 0;
    strcpy(part,name);
    for(i=0;part[i];i++)if(part[i]=='/') {
        part[i]=0;
        if(!missing && pit_exists(part)==0 && !create)missing=1;
        if(!missing && !pit_directory(part,create))return 0;
        part[i]='/';
    }
    if(!missing && pit_exists(name)!=0 && !pit_regular(name))return 0;
    return 1;
}
static int pit_digit(char c)
{
    return c>='0' && c<='9'?c-'0':c>='a' && c<='f'?c-'a'+10:-1;
}
static char *pit_decode(const char *hex)
{
    unsigned n,i;int a,b;char *text;
    if(!hex || (n=(unsigned)strlen(hex))>65536 || n%2)return NULL;
    text=malloc(n/2+1);if(!text)return NULL;
    for(i=0;i<n;i+=2) {
        a=pit_digit(hex[i]);b=pit_digit(hex[i+1]);
        if(a<0 || b<0 || !(a*16+b)){free(text);return NULL;}
        text[i/2]=(char)(a*16+b);
    }
    text[n/2]=0;return text;
}
static char *pit_encode(const char *text)
{
    const char digits[]="0123456789abcdef";unsigned i,n=(unsigned)strlen(text);char *hex;
    if(n>SOURCE_LIMIT)return NULL;hex=malloc(n*2+1);if(!hex)return NULL;
    for(i=0;i<n;i++){hex[i*2]=digits[(unsigned char)text[i]>>4];hex[i*2+1]=digits[(unsigned char)text[i]&15];}
    hex[n*2]=0;return hex;
}
static int pit_map(cJSON *files,int nullable)
{
    cJSON *f,*other;char *bytes;unsigned count=0,total=0;
    if(!cJSON_IsObject(files))return 0;
    cJSON_ArrayForEach(f,files) {
        if(++count>(nullable?256:128) || !f->string || !pit_name(f->string))return 0;
        for(other=files->child;other!=f;other=other->next)if(workspace_name_equal(other->string,f->string))return 0;
        if(nullable && cJSON_IsNull(f))continue;
        if(!cJSON_IsString(f) || !(bytes=pit_decode(f->valuestring)))return 0;
        total+=(unsigned)strlen(bytes);free(bytes);if(total>262144)return 0;
    }
    return 1;
}
static cJSON *pit_load(const char *path)
{
    char *raw=pit_regular(path)?read_text(path,PI_TRANSFER_LIMIT):NULL;cJSON *json=raw?cJSON_ParseWithOpts(raw,NULL,1):NULL;
    free(raw);return json;
}
static int pit_save(const char *path,cJSON *json)
{
    char *raw=cJSON_PrintUnformatted(json);int ok=raw && pit_write(path,raw,PI_TRANSFER_LIMIT);free(raw);return ok;
}
static int pit_same(cJSON *a,cJSON *b)
{
    int an=!a || cJSON_IsNull(a),bn=!b || cJSON_IsNull(b);
    if(an || bn)return an==bn;
    return cJSON_IsString(a) && cJSON_IsString(b) && !strcmp(a->valuestring,b->valuestring);
}
static cJSON *pit_current(const char *name)
{
    char *bytes,*hex;cJSON *value;
    if(!pit_path(name,0))return NULL;
    if(pit_exists(name)==0)return cJSON_CreateNull();
    bytes=read_text(name,SOURCE_LIMIT);if(!bytes)return NULL;
    hex=pit_encode(bytes);free(bytes);value=hex?cJSON_CreateString(hex):NULL;free(hex);return value;
}
/* Checkpoint contains complete original bytes; .bak also remains for deleted
 * sources. A later edit blocks recovery instead of being overwritten. */
static int pit_recover(void)
{
    cJSON *journal,*before,*after,*baseline,*files,*f,*b,*now;char *bytes,backup[192];int ok=0;
    if(pit_exists(".pi-import.json")==0)return 1;
    journal=pit_load(".pi-import.json");if(!journal)return 0;
    before=cJSON_GetObjectItem(journal,"before");after=cJSON_GetObjectItem(journal,"after");
    baseline=cJSON_GetObjectItem(journal,"baseline");files=cJSON_GetObjectItem(baseline,"files");
    if(!pit_map(before,1) || !pit_map(after,1) || !pit_map(files,0) ||
        cJSON_GetArraySize(before)!=cJSON_GetArraySize(after))goto done;
    cJSON_ArrayForEach(f,after) {
        b=cJSON_GetObjectItemCaseSensitive(before,f->string);now=pit_current(f->string);
        if(!b || !now || (!pit_same(now,b) && !pit_same(now,f))) {
            cJSON_Delete(now);printf("Pi import recovery conflict: %s. Original bytes remain in .pi-import.json.\n",f->string);goto done;
        }
        cJSON_Delete(now);
    }
    cJSON_ArrayForEach(f,after) {
        now=pit_current(f->string);ok=now && pit_same(now,f);cJSON_Delete(now);if(ok){ok=0;continue;}
        if(!pit_path(f->string,1))goto done;
        if(cJSON_IsNull(f)) {
            snprintf(backup,sizeof(backup),"%s.bak",f->string);
            if(pit_exists(backup)!=0 && remove(backup))goto done;
            if(rename(f->string,backup))goto done;
        } else {
            bytes=pit_decode(f->valuestring);if(!bytes)goto done;
            ok=pit_write(f->string,bytes,SOURCE_LIMIT);free(bytes);if(!ok)goto done;ok=0;
        }
    }
    if(!pit_save(".pi-baseline.json",baseline))goto done;
    /* Keep the preceding complete journal for manual recovery too. */
    if(pit_exists(".pi-import.saved")!=0 && remove(".pi-import.saved"))goto done;
    ok=rename(".pi-import.json",".pi-import.saved")==0;
done:cJSON_Delete(journal);return ok;
}
static cJSON *pit_baseline(const char *repository,const char *branch,int pulling)
{
    cJSON *doc,*v,*files;
    if(pit_exists(".pi-baseline.json")==0)return cJSON_CreateObject();
    doc=pit_load(".pi-baseline.json");if(!doc)return NULL;
    v=cJSON_GetObjectItem(doc,"repository");
    if(!cJSON_IsString(v) || strcmp(v->valuestring,repository))goto bad;
    v=cJSON_GetObjectItem(doc,"branch");
    if(!cJSON_IsString(v) || (!pulling && strcmp(v->valuestring,branch)))goto bad;
    files=cJSON_GetObjectItem(doc,"files");if(!pit_map(files,0))goto bad;
    files=cJSON_DetachItemFromObject(doc,"files");cJSON_Delete(doc);return files;
bad:puts("Pi baseline belongs to another repository/branch or is invalid. Pull the selected branch before syncing.");cJSON_Delete(doc);return NULL;
}
static int pit_import(cJSON *incoming,const char *repository,const char *branch)
{
    cJSON *old=NULL,*before=NULL,*after=NULL,*base=NULL,*journal=NULL,*names=NULL,*f,*previous,*next,*now;int ok=0;
    if(!pit_recover() || !pit_map(incoming,0))return 0;
    old=pit_baseline(repository,branch,1);before=cJSON_CreateObject();after=cJSON_CreateObject();
    base=cJSON_CreateObject();journal=cJSON_CreateObject();names=cJSON_CreateObject();
    if(!old || !before || !after || !base || !journal || !names)goto done;
    cJSON_ArrayForEach(f,old)cJSON_AddNullToObject(names,f->string);
    cJSON_ArrayForEach(f,incoming) {
        previous=cJSON_GetObjectItem(names,f->string);
        if(previous && strcmp(previous->string,f->string)){puts("Pi source path changed case; review it before importing.");goto done;}
        if(!previous)cJSON_AddNullToObject(names,f->string);
    }
    cJSON_ArrayForEach(f,names) {
        previous=cJSON_GetObjectItemCaseSensitive(old,f->string);next=cJSON_GetObjectItemCaseSensitive(incoming,f->string);
        if(pit_same(previous,next))continue; /* Preserve local edits when Pi has not changed. */
        now=pit_current(f->string);
        if(!now || (!pit_same(now,previous) && !pit_same(now,next))) {
            cJSON_Delete(now);printf("Amiga source conflict: %s. No files imported.\n",f->string);goto done;
        }
        cJSON_AddItemToObject(before,f->string,now);
        cJSON_AddItemToObject(after,f->string,next?cJSON_Duplicate(next,1):cJSON_CreateNull());
    }
    cJSON_AddStringToObject(base,"repository",repository);cJSON_AddStringToObject(base,"branch",branch);
    cJSON_AddItemToObject(base,"files",cJSON_Duplicate(incoming,1));
    cJSON_AddItemToObject(journal,"before",before);before=NULL;
    cJSON_AddItemToObject(journal,"after",after);after=NULL;
    cJSON_AddItemToObject(journal,"baseline",base);base=NULL;
    if(pit_save(".pi-import.json",journal))ok=pit_recover();
    if(ok)puts("Pi sources imported; local edits preserved. Recovery bytes: .pi-import.saved.");
done:cJSON_Delete(old);cJSON_Delete(before);cJSON_Delete(after);cJSON_Delete(base);cJSON_Delete(journal);cJSON_Delete(names);return ok;
}
#endif
