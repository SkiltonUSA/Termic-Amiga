/* Studio313, Dominic Skilton — 2026-12-07
 * - Cache disposable view snapshots in a bounded RAM: drawer.
 * - Read appended log bytes while retaining disk files as the authority.
 * Licence: AGPL-3.0-or-later; see LICENSE. */
#ifndef TERMIC_VIEW_CACHE_H
#define TERMIC_VIEW_CACHE_H
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#if defined(__AMIGA__) || defined(__VBCC__)
#include <dos/dosextens.h>
#include <exec/memory.h>
#include <proto/dos.h>
#include <proto/exec.h>
#else
#include <sys/stat.h>
#include <unistd.h>
#endif
#define VIEW_CACHE_SLOTS 8
#define VIEW_CACHE_LIMIT 262144UL
struct ViewStamp {unsigned long key;long size,date[3];};
struct ViewEntry {char key[544];struct ViewStamp stamp;unsigned long bytes,hash,age;};
struct ViewStore {char root[160];struct ViewEntry entries[VIEW_CACHE_SLOTS];unsigned long age,hits;int made;};
struct LogView {char path[512],*text;struct ViewStamp stamp;unsigned long revision,read_bytes;};
static int view_stamp(const char *path,struct ViewStamp *stamp)
{
 memset(stamp,0,sizeof(*stamp));
#if defined(__AMIGA__) || defined(__VBCC__)
 {BPTR lock=Lock((STRPTR)path,ACCESS_READ);struct FileInfoBlock *fib;int ok=0;
  if(!lock)return 0;fib=AllocDosObject(DOS_FIB,NULL);
  if(fib && Examine(lock,fib)){
   stamp->key=fib->fib_DiskKey;stamp->size=fib->fib_Size;
   stamp->date[0]=fib->fib_Date.ds_Days;stamp->date[1]=fib->fib_Date.ds_Minute;stamp->date[2]=fib->fib_Date.ds_Tick;ok=1;
  }
  if(fib)FreeDosObject(DOS_FIB,fib);UnLock(lock);return ok;}
#else
 {struct stat st;if(stat(path,&st))return 0;
  stamp->key=(unsigned long)st.st_ino;stamp->size=(long)st.st_size;stamp->date[0]=(long)st.st_mtime;
#if defined(__APPLE__) && defined(_POSIX_C_SOURCE) && !defined(_DARWIN_C_SOURCE)
  stamp->date[1]=st.st_mtimensec;
#elif defined(__APPLE__)
  stamp->date[1]=st.st_mtimespec.tv_nsec;
#else
  stamp->date[1]=st.st_mtim.tv_nsec;
#endif
  stamp->date[2]=(long)st.st_ctime;return 1;}
#endif
}
static int view_same(const struct ViewStamp *a,const struct ViewStamp *b)
{return a->key==b->key && a->size==b->size && !memcmp(a->date,b->date,sizeof(a->date));}
static unsigned long view_hash(const void *data,size_t size)
{const unsigned char *p=data;unsigned long h=2166136261UL;while(size--)h=((h^*p++)*16777619UL)&0xffffffffUL;return h;}
static void view_store_init(struct ViewStore *s,const char *directory)
{
 memset(s,0,sizeof(*s));
 if(directory)snprintf(s->root,sizeof(s->root),"%s",directory);
#if defined(__AMIGA__) || defined(__VBCC__)
 else snprintf(s->root,sizeof(s->root),"RAM:TermicCache/%08lx",(ULONG)FindTask(NULL));
#endif
}
static void view_slot_path(const struct ViewStore *s,int slot,char *path)
{sprintf(path,"%s/s%d",s->root,slot);}
static int view_store_put(struct ViewStore *s,const char *key,const struct ViewStamp *stamp,const void *data,size_t bytes)
{
 int i,slot=0,ok;char path[184];FILE *f;
 if(!*s->root || strlen(key)>=sizeof(s->entries[0].key) || bytes>VIEW_CACHE_LIMIT)return 0;
#if defined(__AMIGA__) || defined(__VBCC__)
 if(AvailMem(MEMF_PUBLIC)<bytes+1048576UL)return 0;
 if(!s->made){BPTR lock=CreateDir("RAM:TermicCache");if(lock)UnLock(lock);lock=CreateDir(s->root);if(lock)UnLock(lock);}
#else
 if(!s->made)mkdir(s->root,0700);
#endif
 for(i=0;i<VIEW_CACHE_SLOTS;i++){
  if(!strcmp(s->entries[i].key,key)){slot=i;break;}
  if(s->entries[i].age<s->entries[slot].age)slot=i;
 }
 view_slot_path(s,slot,path);f=fopen(path,"wb");if(!f)return 0;s->made=1;
 ok=fwrite(data,1,bytes,f)==bytes;if(fclose(f))ok=0;
 memset(&s->entries[slot],0,sizeof(s->entries[slot]));
 if(!ok){remove(path);return 0;}
 strcpy(s->entries[slot].key,key);s->entries[slot].stamp=*stamp;
 s->entries[slot].bytes=bytes;s->entries[slot].hash=view_hash(data,bytes);s->entries[slot].age=++s->age;return 1;
}
static void *view_store_get(struct ViewStore *s,const char *key,const struct ViewStamp *stamp,size_t *bytes)
{
 int i,ok;char path[184],*data;FILE *f;struct ViewEntry *e;
 for(i=0;i<VIEW_CACHE_SLOTS;i++)if(!strcmp(s->entries[i].key,key))break;
 if(i==VIEW_CACHE_SLOTS)return NULL;e=s->entries+i;
 if(!view_same(stamp,&e->stamp))return NULL;
 view_slot_path(s,i,path);f=fopen(path,"rb");if(!f)return NULL;
 data=malloc(e->bytes+1);if(!data){fclose(f);return NULL;}
 ok=fread(data,1,e->bytes,f)==e->bytes && fgetc(f)==EOF && !ferror(f);fclose(f);
 if(!ok || view_hash(data,e->bytes)!=e->hash){free(data);return NULL;}
 data[e->bytes]=0;*bytes=e->bytes;e->age=++s->age;s->hits++;return data;
}
static void view_store_close(struct ViewStore *s)
{
 int i;char path[184];
 if(s->made){for(i=0;i<VIEW_CACHE_SLOTS;i++){view_slot_path(s,i,path);remove(path);}
#if defined(__AMIGA__) || defined(__VBCC__)
  DeleteFile(s->root);DeleteFile("RAM:TermicCache");
#else
  rmdir(s->root);
#endif
 }
 memset(s,0,sizeof(*s));
}
static void log_view_close(struct LogView *v)
{free(v->text);memset(v,0,sizeof(*v));}
static int log_prefix(FILE *f,const struct LogView *v)
{
 char edge[64];size_t n=v->stamp.size<64?(size_t)v->stamp.size:64;
 if(!n)return 1;
 if(fseek(f,0,SEEK_SET) || fread(edge,1,n,f)!=n || memcmp(edge,v->text,n))return 0;
 return !fseek(f,v->stamp.size-(long)n,SEEK_SET) && fread(edge,1,n,f)==n && !memcmp(edge,v->text+v->stamp.size-n,n);
}
static const char *log_view_read(struct LogView *v,struct ViewStore *store,const char *path,int append_only)
{
 struct ViewStamp stamp,after;FILE *f;char *next;size_t start=0,n,size,bytes;
 if(strlen(path)>=sizeof(v->path))return NULL;
 if(strcmp(v->path,path)){
  if(v->text)view_store_put(store,v->path,&v->stamp,v->text,(size_t)v->stamp.size);
  free(v->text);v->text=NULL;memset(&v->stamp,0,sizeof(v->stamp));strcpy(v->path,path);v->revision++;
 }
 /* A writer's backup-and-rename gap is not an empty log. */
 if(!view_stamp(path,&stamp) || stamp.size<0 || (unsigned long)stamp.size>VIEW_CACHE_LIMIT)return v->text;
 if(v->text && view_same(&stamp,&v->stamp))return v->text;
 if(!v->text){
  next=view_store_get(store,path,&stamp,&bytes);
  if(next){v->text=next;v->stamp=stamp;v->revision++;return v->text;}
 }
 f=fopen(path,"rb");if(!f)return v->text;
 if(append_only && v->text && stamp.key==v->stamp.key && stamp.size>v->stamp.size){
  v->read_bytes+=v->stamp.size<64?2*v->stamp.size:128;
  if(log_prefix(f,v))start=(size_t)v->stamp.size;
 }
 size=(size_t)stamp.size;next=malloc(size+1);if(!next){fclose(f);return v->text;}
 if(start)memcpy(next,v->text,start);
 n=0;if(!fseek(f,(long)start,SEEK_SET))n=fread(next+start,1,size-start,f);
 v->read_bytes+=n;
 if(n!=size-start || ferror(f)){fclose(f);free(next);return v->text;}fclose(f);next[size]=0;
 if(memchr(next,0,size) || !view_stamp(path,&after) || after.key!=stamp.key || after.size<stamp.size ||
    (after.size==stamp.size && !view_same(&after,&stamp))){free(next);return v->text;}
 if(!v->text || strcmp(v->text,next))v->revision++;
 free(v->text);v->text=next;v->stamp=stamp;return v->text;
}
#endif
