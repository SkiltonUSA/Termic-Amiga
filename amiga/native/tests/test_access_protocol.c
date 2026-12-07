#include "../access_protocol.h"
#include <assert.h>
static unsigned received;
static void frame(void *context,const char *text)
{assert(context==(void *)&received);assert(!strcmp(text,"{\"id\":1}"));received++;}
int main(void)
{
 struct AccessFrame f;char wire[160];unsigned i;
 const char *nonce="0123456789abcdef01234567";
 assert(!access_frame_init(&f,"bad"));assert(access_frame_init(&f,nonce));
 snprintf(wire,sizeof(wire),"shell echo\r\n@TERM_ACCESS wrong {bad}\n@TERM_ACCESS %s {\"id\":1}\n",nonce);
 for(i=0;i<strlen(wire);i++)access_frame_feed(&f,(unsigned char *)wire+i,1,frame,&received);
 assert(received==1);access_frame_feed(&f,(unsigned char *)wire,strlen(wire),frame,&received);assert(received==2);
 access_frame_feed(&f,(unsigned char *)f.prefix,strlen(f.prefix),frame,&received);
 for(i=0;i<ACCESS_FRAME_LIMIT+1;i++)access_frame_feed(&f,(unsigned char *)"x",1,frame,&received);
 assert(f.failed && received==2);access_frame_feed(&f,(unsigned char *)"\n",1,frame,&received);assert(received==2);
 access_frame_free(&f);assert(!f.body);puts("Access frame fragmentation, nonce isolation and overflow refusal passed");return 0;
}
