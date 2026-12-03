#include "change_review.h"
#include "review_diff.h"
#include "workspace.h"
#include "native.h"
#include "vendor/cJSON.h"
#include <stdio.h>
#include <errno.h>
#if defined(__AMIGA__) || defined(__VBCC__)
#include <proto/dos.h>
#endif
#include <stdlib.h>
#include <string.h>
static int path_at(char *out,const char *root,const char *name)
{
    if(!root || strlen(root)+strlen(name)+2>=500)return 0;
    sprintf(out,"%s%s%s",root,*root && root[strlen(root)-1]!='/' && root[strlen(root)-1]!=':'?"/":"",name);
    return 1;
}
static int file_exists(const char *path)
{
#if defined(__AMIGA__) || defined(__VBCC__)
    BPTR lock=Lock((STRPTR)path,ACCESS_READ);
    if(lock){UnLock(lock);return 1;}
    return IoErr()!=ERROR_OBJECT_NOT_FOUND && IoErr()!=ERROR_DIR_NOT_FOUND;
#else
    FILE *f=fopen(path,"rb");if(!f)return errno!=ENOENT;fclose(f);return 1;
#endif
}
static int snapshot_path(char *out,const char *root,int slot,int after)
{
    char name[40];sprintf(name,".review-%02d.%s",slot,after?"after":"before");return path_at(out,root,name);
}
int review_load(struct ChangeReview *review,const char *root)
{
    char path[512],*text;const char *end;cJSON *doc,*items,*item;int i,ok=0;
    memset(review,0,sizeof(*review));if(!path_at(path,root,".review.json"))return 0;
    text=read_text(path,32768);if(!text)return !file_exists(path);
    doc=cJSON_ParseWithOpts(text,&end,1);free(text);if(!doc)return 0;
    items=cJSON_GetObjectItem(doc,"files");
    if(!cJSON_IsArray(items) || cJSON_GetArraySize(items)>REVIEW_MAX)goto done;
    cJSON_ArrayForEach(item,items) {
        cJSON *name=cJSON_GetObjectItem(item,"name"),*slot=cJSON_GetObjectItem(item,"slot"),
            *existed=cJSON_GetObjectItem(item,"existed");struct ReviewEntry *row=&review->entries[review->count];
        if(!cJSON_IsString(name) || !agent_source_name(name->valuestring) || strlen(name->valuestring)>=sizeof(row->name) ||
           !cJSON_IsNumber(slot) || slot->valuedouble!=slot->valueint || slot->valueint<0 ||
           slot->valueint>REVIEW_MAX || !cJSON_IsBool(existed))goto done;
        for(i=0;i<review->count;i++)if(review->entries[i].slot==slot->valueint ||
            workspace_name_equal(review->entries[i].name,name->valuestring))goto done;
        strcpy(row->name,name->valuestring);row->slot=slot->valueint;row->existed=cJSON_IsTrue(existed);review->count++;
    }
    ok=1;
done:cJSON_Delete(doc);if(!ok)review->count=0;return ok;
}
static int review_save(const struct ChangeReview *review,const char *root)
{
    char path[512],*text;cJSON *doc=cJSON_CreateObject(),*items;int i,ok=0;
    if(!doc || !path_at(path,root,".review.json")){cJSON_Delete(doc);return 0;}
    items=cJSON_AddArrayToObject(doc,"files");if(!items){cJSON_Delete(doc);return 0;}
    for(i=0;i<review->count;i++) {
        const struct ReviewEntry *row=&review->entries[i];cJSON *item=cJSON_CreateObject();
        if(!item){cJSON_Delete(doc);return 0;}
        cJSON_AddItemToArray(items,item);
        if(!cJSON_AddStringToObject(item,"name",row->name) || !cJSON_AddNumberToObject(item,"slot",row->slot) ||
           !cJSON_AddBoolToObject(item,"existed",row->existed)){cJSON_Delete(doc);return 0;}
    }
    text=cJSON_PrintUnformatted(doc);if(text)ok=save_text(path,text,32768);
    free(text);cJSON_Delete(doc);return ok;
}
int review_write(const char *root,const char *name,const char *text)
{
    struct ChangeReview review;struct ReviewEntry *row;char path[512],before[512],after[512],*original,*expected;
    int i,j,slot=0,ok=0;
    if(!agent_source_name(name) || !text || strlen(text)>SOURCE_LIMIT ||
       !path_at(path,root,name) || !review_load(&review,root))return 0;
    original=read_text(path,SOURCE_LIMIT);if(!original && file_exists(path))return 0;
    for(i=0;i<review.count;i++)if(workspace_name_equal(review.entries[i].name,name))break;
    if(i==review.count) {
        if(review.count>=REVIEW_MAX)goto done;
        for(slot=0;slot<REVIEW_MAX;slot++) {
            for(j=0;j<review.count;j++)if(review.entries[j].slot==slot)break;
            if(j==review.count)break;
        }
        row=&review.entries[review.count++];strcpy(row->name,name);row->slot=slot;row->existed=original!=NULL;
        if(!snapshot_path(before,root,slot,0) || !save_text(before,original?original:"",SOURCE_LIMIT))goto done;
    } else {
        row=&review.entries[i];
        if(!snapshot_path(after,root,row->slot,1))goto done;
        expected=read_text(after,SOURCE_LIMIT);
        ok=expected && original && !strcmp(expected,original);free(expected);
        if(!ok)goto done;ok=0;
    }
    /* Publish expected result and journal first. Interrupted writes become conflicts,
     * never permission to replace a later user edit during Revert. */
    if(!snapshot_path(after,root,row->slot,1) || !save_text(after,text,SOURCE_LIMIT) || !review_save(&review,root))goto done;
    ok=save_text(path,text,SOURCE_LIMIT);
done:free(original);return ok;
}
int review_resolve(const char *root,int index,int revert)
{
    struct ChangeReview review;struct ReviewEntry row;char path[512],snapshot[512],*current,*expected,*before;
    int ok=0;
    if(!review_load(&review,root) || index<0 || index>=review.count)return 0;
    row=review.entries[index];if(!path_at(path,root,row.name) || !snapshot_path(snapshot,root,row.slot,1))return 0;
    current=read_text(path,SOURCE_LIMIT);expected=read_text(snapshot,SOURCE_LIMIT);
    if(!expected)goto done;
    if(revert) {
        int already_restored;
        if(!snapshot_path(snapshot,root,row.slot,0))goto done;
        before=read_text(snapshot,SOURCE_LIMIT);if(!before)goto done;
        already_restored=row.existed?current && !strcmp(current,before):!current && !file_exists(path);
        if(already_restored) {
            /* A previous revert may have restored the file but failed to save
             * the journal. Verify its backup before completing that operation. */
            char backup[512],*saved;snprintf(backup,sizeof(backup),"%s.bak",path);
            saved=read_text(backup,SOURCE_LIMIT);ok=saved && !strcmp(saved,expected);free(saved);
        } else if(current && !strcmp(current,expected)) {
            if(row.existed)ok=save_text(path,before,SOURCE_LIMIT);
            else {
                char backup[512];snprintf(backup,sizeof(backup),"%s.bak",path);
                remove(backup);ok=rename(path,backup)==0;
            }
        }
        free(before);if(!ok)goto done;ok=0;
    } else if(!current || strcmp(current,expected))goto done;
    memmove(review.entries+index,review.entries+index+1,(review.count-index-1)*sizeof(row));review.count--;
    ok=review_save(&review,root);
done:free(current);free(expected);return ok;
}
char *review_preview(const char *root,int index)
{
    struct ChangeReview review;struct ReviewEntry row;char path[512],*before,*after,*result;size_t size;
    if(!review_load(&review,root) || index<0 || index>=review.count)return NULL;
    row=review.entries[index];if(!snapshot_path(path,root,row.slot,0))return NULL;
    before=read_text(path,SOURCE_LIMIT);if(!snapshot_path(path,root,row.slot,1)){free(before);return NULL;}
    after=read_text(path,SOURCE_LIMIT);if(!before || !after){free(before);free(after);return NULL;}
    size=strlen(before)+strlen(after)+512;result=malloc(size);
    if(result)snprintf(result,size,"File: %s\n\nBEFORE%s\n%s\n\nAFTER\n%s",row.name,row.existed?"":" (new file)",before,after);
    free(before);free(after);return result;
}

char *review_diff_preview(const char *root,int index,int *coarse)
{
 struct ChangeReview review;char path[512],*before,*after,*result;struct ReviewEntry *row;
 *coarse=0;
 if(!review_load(&review,root) || index<0 || index>=review.count)return NULL;
 row=&review.entries[index];if(!snapshot_path(path,root,row->slot,0))return NULL;
 before=read_text(path,SOURCE_LIMIT);
 if(!snapshot_path(path,root,row->slot,1)){free(before);return NULL;}
 after=read_text(path,SOURCE_LIMIT);
 result=before && after?review_unified(before,after,row->name,coarse):NULL;
 free(before);free(after);return result;
}

/* Use the displayed diff's alignment so a selected change is exactly what
 * Accept/Revert operates on, including the bounded large-change fallback. */
static unsigned long review_hash(const char *s)
{
    unsigned long h=2166136261UL;
    while(*s)h=((h^(unsigned char)*s++)*16777619UL)&0xffffffffUL;
    return h;
}
static int review_pair(const char *root,int index,char **before,char **after,struct ChangeReview *set)
{
    char path[512];
    *before=*after=NULL;
    if(!review_load(set,root) || index<0 || index>=set->count)return 0;
    if(!snapshot_path(path,root,set->entries[index].slot,0))return 0;
    *before=read_text(path,SOURCE_LIMIT);
    if(snapshot_path(path,root,set->entries[index].slot,1))*after=read_text(path,SOURCE_LIMIT);
    return *before && *after;
}
int review_hunks(const char *root,int index,struct ReviewHunk *hunks,int capacity,int *coarse)
{
    struct ChangeReview set;char *a=NULL,*b=NULL,*diff=NULL,*p,*next;
    struct DiffLine *al=NULL,*bl=NULL;size_t na=0,nb=0,ai=0,bi=0;
    int count=0,active=0,k,result=-1;unsigned long ah,bh;
    *coarse=0;
    if(!review_pair(root,index,&a,&b,&set))goto done;
    if(!strcmp(a,b)){result=0;goto done;}
    diff=review_unified(a,b,set.entries[index].name,coarse);
    al=diff_lines(a,&na);bl=diff_lines(b,&nb);
    if(!diff || !al || !bl)goto done;
    ah=review_hash(a);bh=review_hash(b);p=diff;
    for(k=0;k<3;k++){p=strchr(p,'\n');if(!p)goto done;p++;}
    while(*p) {
        struct ReviewHunk *h;
        next=strchr(p,'\n');next=next?next+1:p+strlen(p);
        if(*p==' ') {active=0;ai++;bi++;}
        else if(*p=='-' || *p=='+') {
            if(!active) {
                if(count>=capacity){result=-2;goto done;}
                h=hunks+count++;memset(h,0,sizeof(*h));
                h->before_hash=ah;h->after_hash=bh;
                h->a_start=ai<na?(unsigned)(al[ai].text-a):(unsigned)strlen(a);
                h->b_start=bi<nb?(unsigned)(bl[bi].text-b):(unsigned)strlen(b);
                h->a_end=h->a_start;h->b_end=h->b_start;
                h->a_line=(unsigned)ai+1;h->b_line=(unsigned)bi+1;active=1;
            }
            h=hunks+count-1;
            if(*p=='-') {h->a_end+=(unsigned)al[ai++].length;h->a_count++;}
            else {h->b_end+=(unsigned)bl[bi++].length;h->b_count++;}
        }
        p=next;
    }
    result=count;
done:free(a);free(b);free(diff);free(al);free(bl);return result;
}
static char *review_splice(const char *base,unsigned start,unsigned end,const char *part,unsigned first,unsigned last)
{
    size_t n=strlen(base),m=strlen(part),size;char *out;
    if(start>end || end>n || first>last || last>m)return NULL;
    size=n-(end-start)+(last-first);if(size>SOURCE_LIMIT)return NULL;
    out=malloc(size+1);if(!out)return NULL;
    memcpy(out,base,start);memcpy(out+start,part+first,last-first);
    memcpy(out+start+last-first,base+end,n-end+1);return out;
}
int review_resolve_hunk(const char *root,int index,const struct ReviewHunk *hunk,int revert)
{
    struct ChangeReview set;struct ReviewHunk *all=NULL;struct ReviewEntry *row;
    char *a=NULL,*b=NULL,*current=NULL,*replacement=NULL,path[512],snapshot[512];
    int n,coarse,i,j,slot,ok=0;
    all=malloc(REVIEW_HUNKS*sizeof(*all));if(!all)return 0;
    n=review_hunks(root,index,all,REVIEW_HUNKS,&coarse);
    for(i=0;i<n;i++)if(!memcmp(all+i,hunk,sizeof(*hunk)))break;
    if(i>=n)goto done;
    if(n==1){ok=review_resolve(root,index,revert);goto done;}
    if(!review_pair(root,index,&a,&b,&set))goto done;
    if(review_hash(a)!=hunk->before_hash || review_hash(b)!=hunk->after_hash)goto done;
    row=set.entries+index;
    if(!path_at(path,root,row->name))goto done;
    current=read_text(path,SOURCE_LIMIT);if(!current || strcmp(current,b))goto done;
    replacement=revert?review_splice(b,hunk->b_start,hunk->b_end,a,hunk->a_start,hunk->a_end):
                       review_splice(a,hunk->a_start,hunk->a_end,b,hunk->b_start,hunk->b_end);
    if(!replacement)goto done;
    /* Copy-on-write snapshots. An interrupted journal save cannot alter the
     * previous baseline. Leave old snapshots for journal .bak recovery. */
    for(slot=0;slot<=REVIEW_MAX;slot++) {
        for(j=0;j<set.count;j++)if(set.entries[j].slot==slot)break;
        if(j==set.count)break;
    }
    if(slot>REVIEW_MAX)goto done;
    if(!snapshot_path(snapshot,root,slot,0) || !save_text(snapshot,revert?a:replacement,SOURCE_LIMIT))goto done;
    if(!snapshot_path(snapshot,root,slot,1) || !save_text(snapshot,revert?replacement:b,SOURCE_LIMIT))goto done;
    row->slot=slot;if(!revert)row->existed=1;
    if(!review_save(&set,root))goto done;
    /* A failed source write leaves a conflict, never permission to overwrite
     * a subsequent user edit. The preceding journal is kept in .json.bak. */
    ok=!revert || save_text(path,replacement,SOURCE_LIMIT);
done:free(all);free(a);free(b);free(current);free(replacement);return ok;
}
char *review_hunk_preview(const char *root,int index,const struct ReviewHunk *hunk)
{
    struct ChangeReview set;char *a=NULL,*b=NULL,*out=NULL,*diff;int coarse;
    if(!review_pair(root,index,&a,&b,&set))goto done;
    if(review_hash(a)!=hunk->before_hash || review_hash(b)!=hunk->after_hash ||
       hunk->a_start>hunk->a_end || hunk->a_end>strlen(a) ||
       hunk->b_start>hunk->b_end || hunk->b_end>strlen(b))goto done;
    a[hunk->a_end]=0;b[hunk->b_end]=0;
    diff=review_unified(a+hunk->a_start,b+hunk->b_start,set.entries[index].name,&coarse);
    if(diff) {
        out=malloc(strlen(diff)+200);
        if(out)sprintf(out,"Change at original line %u, generated line %u\n%s",hunk->a_line,hunk->b_line,diff);
        free(diff);
    }
done:free(a);free(b);return out;
}
