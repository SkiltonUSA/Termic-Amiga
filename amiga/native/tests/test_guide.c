#include "../guide_document.h"
#include <stdio.h>
#include <assert.h>
static const char valid[]="@DATABASE Demo.guide\n@NODE MAIN \"Contents\"\n@{b}Hello@{ub}\n@{\"Next topic\" LINK next}\n@ENDNODE\n@NODE Next \"Second chapter\"\nSafe text\n@ENDNODE\n";
int main(int argc,char **argv)
{
 struct GuideDocument doc;struct GuideLink links[GUIDE_LINKS];char *text,*render;int n,i;FILE *f;long size;
 memset(&doc,0,sizeof(doc));assert(guide_parse(&doc,valid));assert(doc.count==2 && guide_find(&doc,"next")==1);
 render=guide_render(&doc,0,links,&n);assert(render && !strcmp(render,"Hello\nNext topic\n") && n==1 && links[0].target==1);free(render);
 render=guide_render_colours(&doc,0,links,&n);assert(render && !strcmp(render,"Hello\n\033P[FFB86C]Next topic\033P[E6EDF3]\n") && n==1 && links[0].target==1);free(render);
 assert(guide_parse(&doc,"@NODE MAIN \"A\"\nNext topic @{\"Next topic\" LINK MAIN} after @{\"Again\" LINK MAIN}!\n@ENDNODE\n"));
 render=guide_render_colours(&doc,0,links,&n);assert(render && !strcmp(render,"Next topic \033P[FFB86C]Next topic\033P[E6EDF3] after \033P[FFB86C]Again\033P[E6EDF3]!\n") && n==2);assert(guide_link_at(links,n,11,0)==0);
 assert(guide_link_at(links,n,20,0)==0);
 assert(guide_link_at(links,n,21,0)==-1);
 assert(guide_link_at(links,n,0,0)==-1); /* Same words outside the link. */
 assert(guide_link_at(links,n,28,0)==1);
 assert(guide_link_at(links,n,28,1)==-1);
 assert(guide_link_at(links,n,-1,0)==-1);free(render);
 assert(guide_parse(&doc,"@NODE MAIN \"A\"\nfirst\r\n\t@{b}@{\"Tabs\" LINK MAIN}@{ub} end\n@ENDNODE\n"));
 render=guide_render_colours(&doc,0,links,&n);assert(render && n==1);
 assert(links[0].line==1 && links[0].column==1 && links[0].length==4);
 assert(guide_link_at(links,n,1,1)==0 && guide_link_at(links,n,5,1)==-1);free(render);
 assert(guide_parse(&doc,valid));
 assert(!guide_parse(&doc,"@NODE MAIN \"Missing end\"\nbody"));assert(doc.count==2);
 assert(!guide_parse(&doc,"@NODE MAIN \"A\"\n@NODE X \"B\"\n@ENDNODE\n"));
 assert(!guide_parse(&doc,"@NODE MAIN \"A\"\n@ENDNODE\n@NODE main \"B\"\n@ENDNODE\n"));
 assert(!guide_parse(&doc,"@NODE X \"No contents\"\n@ENDNODE\n"));
 assert(guide_parse(&doc,"@NODE MAIN \"A\"\n@{\"Unsafe\" SYSTEM execute}\n@ENDNODE\n"));assert(!guide_render(&doc,0,links,&n));
 assert(guide_parse(&doc,"@NODE MAIN \"A\"\n@{\"Missing\" LINK nope}\n@ENDNODE\n"));assert(!guide_render(&doc,0,links,&n));
 assert(guide_parse(&doc,"@NODE MAIN \"A\"\n@{\"Broken LINK MAIN}\n@ENDNODE\n"));assert(!guide_render(&doc,0,links,&n));
 assert(guide_parse(&doc,"@NODE MAIN \"A\"\ntext\33P[FF0000]\r\n@ENDNODE\n"));render=guide_render(&doc,0,links,&n);assert(render && !strchr(render,27) && !strchr(render,'\r'));free(render);
 text=malloc(GUIDE_LIMIT+2);memset(text,'x',GUIDE_LIMIT+1);text[GUIDE_LIMIT+1]=0;assert(!guide_parse(&doc,text));free(text);
 assert(argc==2);f=fopen(argv[1],"rb");assert(f);fseek(f,0,SEEK_END);size=ftell(f);rewind(f);assert(size>0 && size<=GUIDE_LIMIT);
 text=malloc(size+1);assert(text && fread(text,1,size,f)==(size_t)size);text[size]=0;fclose(f);
 assert(guide_parse(&doc,text));free(text);assert(guide_find(&doc,"TINY")>=0 && guide_find(&doc,"activitymonitor")>=0);
 {const char *line=doc.nodes[guide_find(&doc,"MAIN")].body;
  while(*line){const char *end=strchr(line,'\n'),*link=strstr(line," LINK ");
   if(!end)end=line+strlen(line);
   if(link && link<end){const char *second=strstr(link+6," LINK ");assert(!second || second>=end);}
   line=*end?end+1:end;
  }
 }
 for(i=0;i<doc.count;i++){render=guide_render(&doc,i,links,&n);assert(render && !strstr(render,"@{") && n<=GUIDE_LINKS);free(render);}
 printf("GUIDE_PASS: %d shipped chapters, all local links resolved\n",doc.count);guide_free(&doc);assert(!doc.storage && !doc.count);return 0;
}
