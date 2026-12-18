#define _POSIX_C_SOURCE 200809L
#include "../catalog_cache.h"
#include <assert.h>
static void write_file(const char *path,const char *text,const char *mode)
{FILE *f=fopen(path,mode);assert(f);assert(fwrite(text,1,strlen(text),f)==strlen(text));assert(!fclose(f));}
int main(void)
{
 struct ViewStore store;struct LogView v={0};struct ViewStamp stamp={0};struct ViewCatalog *c,*restored;
 unsigned long before,rev,hits;char *bytes,large[10001],key[32],slot[184];size_t size;int i;
 view_store_init(&store,"ram-cache");memset(large,'a',sizeof(large)-1);large[sizeof(large)-1]=0;
 write_file("one.log",large,"wb");assert(!strcmp(log_view_read(&v,&store,"one.log",1),large));
 before=v.read_bytes;rev=v.revision;assert(log_view_read(&v,&store,"one.log",1));assert(v.read_bytes==before && v.revision==rev);
 write_file("one.log","\ntail","ab");assert(strstr(log_view_read(&v,&store,"one.log",1),"tail"));
 assert(v.read_bytes-before==133); /* two 64-byte anchors and the five new bytes */
 write_file("two.log","second","wb");assert(!strcmp(log_view_read(&v,&store,"two.log",1),"second"));
 before=v.read_bytes;hits=store.hits;
 assert(strstr(log_view_read(&v,&store,"one.log",1),"tail"));assert(v.read_bytes==before && store.hits==hits+1);
 write_file("one.log","short","wb");assert(!strcmp(log_view_read(&v,&store,"one.log",1),"short"));
 write_file("replacement","equal","wb");assert(!rename("replacement","one.log"));
 assert(!strcmp(log_view_read(&v,&store,"one.log",1),"equal"));
 assert(!rename("one.log","backup"));assert(!strcmp(log_view_read(&v,&store,"one.log",1),"equal"));
 write_file("one.log","new generation","wb");assert(!strcmp(log_view_read(&v,&store,"one.log",1),"new generation"));
 /* Atomic replacement of a growing transcript must not append its new body. */
 write_file("transcript","agent","wb");assert(!strcmp(log_view_read(&v,&store,"transcript",0),"agent"));
 write_file("replacement","replacement response","wb");assert(!rename("replacement","transcript"));
 assert(!strcmp(log_view_read(&v,&store,"transcript",0),"replacement response"));
 for(i=0;i<10;i++){sprintf(key,"entry%d",i);assert(view_store_put(&store,key,&stamp,"fixture",7));}
 assert(!view_store_get(&store,"entry0",&stamp,&size));
 bytes=view_store_get(&store,"entry9",&stamp,&size);assert(bytes && size==7 && !strcmp(bytes,"fixture"));free(bytes);
 for(i=0;i<VIEW_CACHE_SLOTS;i++)if(!strcmp(store.entries[i].key,"entry9"))break;
 view_slot_path(&store,i,slot);write_file(slot,"corrupt","wb");assert(!view_store_get(&store,"entry9",&stamp,&size));
 assert(!view_store_put(&store,"oversized",&stamp,"x",VIEW_CACHE_LIMIT+1));
 assert(!mkdir("workspace",0700));assert(!mkdir("workspace/nested",0700));
 c=calloc(1,sizeof(*c));assert(c);c->complete=1;c->count=1;strcpy(c->names[0],"nested/main.c");
 catalog_record(c,"workspace");catalog_record(c,"workspace/nested");catalog_put(&store,"workspace",c);
 restored=catalog_get(&store,"workspace");assert(restored && restored->count==1 && !strcmp(restored->names[0],"nested/main.c"));free(restored);
 write_file("workspace/nested/new.c","new","wb");assert(!catalog_get(&store,"workspace"));free(c);
 log_view_close(&v);view_store_close(&store);assert(access("ram-cache",F_OK));
 /* An unavailable cache is an optimisation miss, never a log-read failure. */
 view_store_init(&store,"missing/cache");assert(log_view_read(&v,&store,"one.log",1));assert(log_view_read(&v,&store,"two.log",1));
 assert(log_view_read(&v,&store,"one.log",1));log_view_close(&v);view_store_close(&store);
 puts("View cache: appended bytes, replacement, truncation, RAM reuse/eviction, corruption, catalogue invalidation and fallback PASS");return 0;
}
