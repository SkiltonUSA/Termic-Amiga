#if !defined(__AMIGA__) && !defined(__VBCC__)
#define _DEFAULT_SOURCE
#endif
#include "project_search.h"
#include "workspace.h"
#include "native.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <ctype.h>
#if defined(__AMIGA__) || defined(__VBCC__)
#include <dos/dos.h>
#include <dos/dosextens.h>
#include <proto/dos.h>
struct SearchFrame {char relative[184];BPTR lock;struct FileInfoBlock *fib;};
#else
#include <dirent.h>
#include <sys/stat.h>
struct SearchFrame {char relative[184];DIR *dir;};
#endif
static int search_path(char *out,size_t size,const char *root,const char *relative)
{
    size_t n=strlen(root);
    if(n+strlen(relative)+2>size)return 0;
    snprintf(out,size,"%s%s%s",root,n && root[n-1]!='/' && root[n-1]!=':'?"/":"",relative);return 1;
}
static int search_directory(const char *name)
{
    static const char *excluded[]={"Tasks","SDK","Tools","node_modules","Backup","Acceptance",NULL};int i;
    if(*name=='.')return !strcmp(name,".agents");
    for(i=0;excluded[i];i++)if(workspace_name_equal(name,excluded[i]))return 0;
    return 1;
}
static int search_push(struct ProjectSearch *s,const char *relative)
{
    char path[600];struct SearchFrame *f;
    if(s->depth>=SEARCH_DEPTH || strlen(relative)>=184){s->limited=1;return 0;}
    if(!search_path(path,sizeof(path),s->root,relative))return 0;
    f=s->frames+s->depth;memset(f,0,sizeof(*f));strcpy(f->relative,relative);
#if defined(__AMIGA__) || defined(__VBCC__)
    f->lock=Lock((STRPTR)path,ACCESS_READ);f->fib=AllocDosObject(DOS_FIB,NULL);
    if(!f->lock || !f->fib || !Examine(f->lock,f->fib)) {
        if(f->lock)UnLock(f->lock);if(f->fib)FreeDosObject(DOS_FIB,f->fib);return 0;
    }
#else
    f->dir=opendir(path);if(!f->dir)return 0;
#endif
    s->depth++;return 1;
}
static void search_pop(struct ProjectSearch *s)
{
    struct SearchFrame *f=s->frames+--s->depth;
#if defined(__AMIGA__) || defined(__VBCC__)
    UnLock(f->lock);FreeDosObject(DOS_FIB,f->fib);
#else
    closedir(f->dir);
#endif
}
void project_search_close(struct ProjectSearch *s)
{
    while(s->depth)search_pop(s);
    free(s->frames);s->frames=NULL;s->running=0;
}
int project_search_start(struct ProjectSearch *s,const char *root,const char *query,int match_case)
{
    project_search_close(s);memset(s,0,sizeof(*s));
    if(!root || !query || !*query || strlen(root)>=sizeof(s->root) || strlen(query)>=sizeof(s->query) ||
       strchr(query,'\n') || strchr(query,'\r'))return 0;
    strcpy(s->root,root);strcpy(s->query,query);s->match_case=match_case;
    s->frames=calloc(SEARCH_DEPTH,sizeof(*s->frames));
    if(!s->frames || !search_push(s,"")){project_search_close(s);s->failed=1;return 0;}
    s->running=1;return 1;
}
static void search_file(struct ProjectSearch *s,const char *relative,const char *path)
{
    char *text,*line,*end,*p;size_t size,length=strlen(s->query),j;unsigned number=1;FILE *f;
    /* Read an extra byte to distinguish a bounded file from truncation. Binary
     * text is rejected before displaying it; never search live job logs. */
    f=fopen(path,"rb");if(!f){s->skipped++;return;}
    text=malloc(SOURCE_LIMIT+2);if(!text){fclose(f);s->failed=1;return;}
    size=fread(text,1,SOURCE_LIMIT+1,f);
    if(ferror(f) || size>SOURCE_LIMIT || memchr(text,0,size)) {s->skipped++;fclose(f);free(text);return;}
    fclose(f);text[size]=0;s->files++;line=text;
    while(*line && s->count<SEARCH_MAX) {
        end=strchr(line,'\n');if(!end)end=line+strlen(line);
        for(p=line;(size_t)(end-p)>=length;p++) {
            for(j=0;j<length;j++)if(s->match_case?p[j]!=s->query[j]:
               tolower((unsigned char)p[j])!=tolower((unsigned char)s->query[j]))break;
            if(j==length) {
                struct SearchHit *hit=s->hits+s->count++;size_t n=(size_t)(end-line);
                strcpy(hit->path,relative);hit->line=number;hit->column=(unsigned)(p-line);
                if(n>=sizeof(hit->excerpt))n=sizeof(hit->excerpt)-1;
                for(j=0;j<n;j++)hit->excerpt[j]=(unsigned char)line[j]<32?' ':line[j];
                hit->excerpt[n]=0;break;
            }
        }
        line=*end?end+1:end;number++;
    }
    free(text);
    if(s->count==SEARCH_MAX)s->limited=1;
}
int project_search_step(struct ProjectSearch *s)
{
    struct SearchFrame *f;char relative[184],path[600];const char *name;int directory=0,regular=0;
    if(!s->running)return 0;
    if(!s->depth || s->count>=SEARCH_MAX || s->entries>=4096 || s->failed) {
        if(s->entries>=4096)s->limited=1;
        project_search_close(s);return 0;
    }
    f=s->frames+s->depth-1;
#if defined(__AMIGA__) || defined(__VBCC__)
    if(!ExNext(f->lock,f->fib)) {
        if(IoErr()!=ERROR_NO_MORE_ENTRIES)s->skipped++;
        search_pop(s);return 1;
    }
    name=f->fib->fib_FileName;directory=f->fib->fib_DirEntryType==ST_USERDIR;regular=f->fib->fib_DirEntryType==ST_FILE;
#else
    {struct dirent *entry=readdir(f->dir);
     if(!entry){search_pop(s);return 1;}name=entry->d_name;}
#endif
    if(!strcmp(name,".") || !strcmp(name,".."))return 1;
    s->entries++;
    if(strlen(f->relative)+strlen(name)+2>=sizeof(relative)){s->skipped++;return 1;}
    snprintf(relative,sizeof(relative),"%s%s%s",f->relative,*f->relative?"/":"",name);
    if(!search_path(path,sizeof(path),s->root,relative)){s->skipped++;return 1;}
#if !defined(__AMIGA__) && !defined(__VBCC__)
    {struct stat st;if(lstat(path,&st)){s->skipped++;return 1;}
     directory=S_ISDIR(st.st_mode);regular=S_ISREG(st.st_mode);}
#endif
    if(directory && search_directory(name)) {if(!search_push(s,relative))s->skipped++;}
    else if(regular && (agent_source_name(relative) || guidance_name(relative)))search_file(s,relative,path);
    return 1;
}
