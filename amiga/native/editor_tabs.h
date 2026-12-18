/* Studio313, Dominic Skilton — 17 December 2026
 * - Keep a bounded set of open files and positions for each recent task.
 * - Rank quick-open results using the in-memory catalogue.
 * Licence: AGPL-3.0-or-later. */
#ifndef TERMIC_EDITOR_TABS_H
#define TERMIC_EDITOR_TABS_H
#include "workspace.h"
#include <string.h>
#include <ctype.h>
#define TAB_COUNT 4
#define EDITOR_PLACES 8
struct FileTab { char file[184]; unsigned long x,y,used; };
struct EditorPlace {
    char task[384];
    struct FileTab tabs[TAB_COUNT];
    int active,count;
    unsigned long clock;
};
static int tab_find(const struct EditorPlace *p,const char *file)
{
    int i;
    for(i=0;i<p->count;i++)if(workspace_name_equal(p->tabs[i].file,file))return i;
    return -1;
}
static struct FileTab *tab_visit(struct EditorPlace *p,const char *file)
{
    int i,k=tab_find(p,file);
    if(k<0) {
        if(p->count<TAB_COUNT)k=p->count++;
        else {
            k=0;
            for(i=1;i<TAB_COUNT;i++)if(p->tabs[i].used<p->tabs[k].used)k=i;
        }
        memset(&p->tabs[k],0,sizeof(p->tabs[k]));
        strcpy(p->tabs[k].file,file);
    }
    p->active=k;
    p->tabs[k].used=++p->clock;
    return p->tabs+k;
}
static void tab_remove(struct EditorPlace *p,int k)
{
    if(k<0 || k>=p->count)return;
    p->count--;
    memmove(p->tabs+k,p->tabs+k+1,(p->count-k)*sizeof(p->tabs[0]));
    if(p->active>k || (p->active==p->count && p->count))p->active--;
}
/* Prefer a contiguous match at a word boundary. A basename beats a directory. */
static int quick_score(const char *path,const char *query)
{
    int score=0,run=0;
    const char *p=path,*base=strrchr(path,'/');
    base=base?base+1:path;
    if(!*query)return 1;
    while(*p && *query) {
        if(tolower((unsigned char)*p)==tolower((unsigned char)*query)) {
            score+=1+run+(p>=base?3:0);
            if(p==path || strchr("/ _-.",p[-1]))score+=8;
            run+=6;query++;
        } else run=0;
        p++;
    }
    return *query?0:score;
}
/* Complete only the common suffix. Ambiguous spellings never pick a winner. */
static int identifier_byte(unsigned char ch)
{return isalnum(ch) || ch=='_';}
/* Look up the word under or immediately before the insertion point. */
static const char *editor_position(const char *p,unsigned long x,unsigned long y)
{
    while(y){
        p=strchr(p,'\n');if(!p)return NULL;
        p++;y--;
    }
    while(x){if(!*p || *p=='\n')return NULL;x--;p++;}
    return p;
}
static int identifier_at(const char *text,unsigned long x,unsigned long y,char name[80])
{
    const char *first=editor_position(text,x,y),*last=first;
    if(!first)return 0;
    while(first>text && identifier_byte(first[-1]))first--;
    while(identifier_byte(*last))last++;
    if(first==last || last-first>=80 || isdigit((unsigned char)*first))return 0;
    memcpy(name,first,last-first);name[last-first]=0;return 1;
}
static int identifier_tail(const char *text,unsigned long x,unsigned long y,char tail[80])
{
    const char *p=editor_position(text,x,y),*prefix,*word;
    size_t n,common=0,i;
    int found=0;
    if(!p || identifier_byte(*p))return 0;
    prefix=p;
    while(prefix>text && identifier_byte(prefix[-1]))prefix--;
    n=p-prefix;
    if(n<2 || n>78 || isdigit((unsigned char)*prefix))return 0;
    for(p=text;*p;){
        if(!identifier_byte(*p)){p++;continue;}
        word=p;
        while(identifier_byte(*p))p++;
        if((size_t)(p-word)<=n || p-word>=80 || memcmp(word,prefix,n))continue;
        if(!found){
            common=p-word-n;
            memcpy(tail,word+n,common);found=1;
        } else {
            for(i=0;i<common && word+n+i<p && tail[i]==word[n+i];i++){}
            common=i;if(!common)return 0;
        }
    }
    tail[common]=0;return common!=0;
}
#endif
