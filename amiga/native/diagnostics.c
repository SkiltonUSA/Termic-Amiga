#include "diagnostics.h"
#include "workspace.h"
#include <stdlib.h>
#include <string.h>

/* A compiler log can contain thousands of ordinary lines. Never search
 * beyond this one for VBCC's marker or the closing filename quote. */
static const char *line_marker(const char *p,const char *end)
{
    while(end-p>=9) {
        p=memchr(p,' ',end-p-8);
        if(!p)return NULL;
        if(!memcmp(p," in line ",9))return p;
        p++;
    }
    return NULL;
}
int diagnostics_update(const char *log,struct Diagnostic *rows,int limit,struct DiagnosticCursor *cursor)
{
    int count=cursor->complete;const char *p,*end,*where,*quote,*stop,*colon;char path[184];long line,column;
    if(!log || !rows || limit<1)return 0;
    p=log+cursor->offset;
    while(*p && count<limit) {
        size_t n;end=strchr(p,'\n');if(!end)end=p+strlen(p);line=column=0;*path=0;
        if(end-p>=8 && !memcmp(p,"[Group] ",8)){
            if(!*end)break;
            p=end+1;cursor->offset=p-log;cursor->complete=count;
            continue;
        }
        where=line_marker(p,end);
        if(where) {
            char *after;line=strtol(where+9,&after,10);
            quote=after<end?memchr(after,'"',end-after):NULL;
            stop=quote?memchr(quote+1,'"',end-quote-1):NULL;
            if(stop && (n=stop-quote-1)<sizeof(path)) {memcpy(path,quote+1,n);path[n]=0;}
        } else {
            colon=memchr(p,':',end-p);
            if(colon && (n=colon-p)<sizeof(path)) {
                char *after;memcpy(path,p,n);path[n]=0;line=strtol(colon+1,&after,10);
                if(after>=end || *after!=':')line=0;
                else if(after+1<end && after[1]>='0' && after[1]<='9'){
                    long col=strtol(after+1,&after,10);
                    if(after<end && *after==':' && col>0 && col<=32768)column=col-1;
                }
            }
        }
        if(line>0 && line<=1000000 && source_name(path)) {
            struct Diagnostic *row=&rows[count++];strcpy(row->path,path);row->line=line;row->column=column;
            n=end-p;if(n>=sizeof(row->message))n=sizeof(row->message)-1;
            memcpy(row->message,p,n);row->message[n]=0;
            for(n=0;row->message[n];n++)if((unsigned char)row->message[n]<32)row->message[n]=' ';
        }
        if(!*end)break;
        p=end+1;
        cursor->offset=p-log;
        cursor->complete=count;
    }
    return count;
}
int diagnostics_parse(const char *log,struct Diagnostic *rows,int limit)
{
    struct DiagnosticCursor cursor={0};
    return diagnostics_update(log,rows,limit,&cursor);
}
