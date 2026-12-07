/* Bounded frame decoder. Console setup/echo is ignored; only this session's
 * nonce-tagged JSON reaches the owner UI. The nonce is correlation, not auth. */
#ifndef TERMIC_ACCESS_PROTOCOL_H
#define TERMIC_ACCESS_PROTOCOL_H
#include <stdlib.h>
#include <string.h>
#include <stdio.h>
#define ACCESS_FRAME_LIMIT 262144
struct AccessFrame {char prefix[40],*body;unsigned match,used;int collecting,failed;};
static int access_frame_init(struct AccessFrame *f,const char *nonce)
{
 unsigned i;memset(f,0,sizeof(*f));if(strlen(nonce)!=24)return 0;
 for(i=0;i<24;i++)if(!strchr("0123456789abcdef",nonce[i]))return 0;
 snprintf(f->prefix,sizeof(f->prefix),"@TERM_ACCESS %s ",nonce);
 f->body=malloc(ACCESS_FRAME_LIMIT+1);return f->body!=NULL;
}
static void access_frame_free(struct AccessFrame *f){free(f->body);memset(f,0,sizeof(*f));}
static void access_frame_feed(struct AccessFrame *f,const unsigned char *bytes,unsigned size,
 void (*receive)(void *,const char *),void *context)
{
 unsigned i,n=strlen(f->prefix);if(!f->body || f->failed)return;
 for(i=0;i<size;i++) {
  unsigned char c=bytes[i];
  if(!f->collecting){
   if(c==(unsigned char)f->prefix[f->match])f->match++;
   else f->match=c==(unsigned char)f->prefix[0]?1:0;
   if(f->match==n){f->collecting=1;f->used=0;f->match=0;}
  } else if(c=='\n') {
   f->body[f->used]=0;f->collecting=0;f->used=0;receive(context,f->body);
  } else {
   if(f->used==ACCESS_FRAME_LIMIT || !c){f->failed=1;return;}
   f->body[f->used++]=(char)c;
  }
 }
}
#endif
