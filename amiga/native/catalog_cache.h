/* Studio313, Dominic Skilton — 2026-12-07
 * - Keep derived file catalogues in RAM: between workspace switches.
 * - Validate every visited directory before reusing a catalogue.
 * Licence: AGPL-3.0-or-later; see LICENSE. */
#ifndef TERMIC_CATALOG_CACHE_H
#define TERMIC_CATALOG_CACHE_H
#include "view_cache.h"
#define CATALOG_FILES 128
#define CATALOG_DIRS 64
struct CatalogDirectory {char path[512];struct ViewStamp stamp;};
struct ViewCatalog {
 int count,directories,complete;
 struct CatalogDirectory dirs[CATALOG_DIRS];
 char names[CATALOG_FILES][184];
};
static void catalog_record(struct ViewCatalog *c,const char *directory)
{
 struct CatalogDirectory *d;
 if(!c || !c->complete)return;
 if(c->directories==CATALOG_DIRS || strlen(directory)>=sizeof(c->dirs[0].path)){c->complete=0;return;}
 d=c->dirs+c->directories;
 if(!view_stamp(directory,&d->stamp)){c->complete=0;return;}
 strcpy(d->path,directory);c->directories++;
}
static int catalog_valid(const struct ViewCatalog *c)
{
 int i;struct ViewStamp now;
 if(!c->complete || c->count<0 || c->count>CATALOG_FILES || c->directories<1 || c->directories>CATALOG_DIRS)return 0;
 for(i=0;i<c->directories;i++)
  if(!view_stamp(c->dirs[i].path,&now) || !view_same(&now,&c->dirs[i].stamp))return 0;
 return 1;
}
static struct ViewCatalog *catalog_get(struct ViewStore *store,const char *root)
{
 char key[544];struct ViewStamp stamp;size_t bytes;struct ViewCatalog *c;
 if(!view_stamp(root,&stamp))return NULL;
 snprintf(key,sizeof(key),"catalog:%s",root);c=view_store_get(store,key,&stamp,&bytes);
 if(c && (bytes!=sizeof(*c) || !catalog_valid(c))){free(c);c=NULL;}
 return c;
}
static void catalog_put(struct ViewStore *store,const char *root,const struct ViewCatalog *c)
{
 char key[544];struct ViewStamp stamp;
 if(!catalog_valid(c) || !view_stamp(root,&stamp))return;
 snprintf(key,sizeof(key),"catalog:%s",root);view_store_put(store,key,&stamp,c,sizeof(*c));
}
#endif
