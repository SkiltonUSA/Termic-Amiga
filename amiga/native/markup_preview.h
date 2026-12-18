/* Inert source previews. All tokens point into the exported editor buffer.
 * No URLs, includes, styles or scripts are resolved. */
#ifndef TERMIC_MARKUP_PREVIEW_H
#define TERMIC_MARKUP_PREVIEW_H
#include <ctype.h>
#include <stdlib.h>
#include <string.h>

struct MarkupTag {
    char name[25];
    const char *attrs,*end;
    int close,empty;
};
static int mp_space(char c){return c==' ' || c=='\n' || c=='\r' || c=='\t' || c=='\f';}

/* Read a tag without treating a quoted '>' as its end. */
static const char *mp_tag(const char *p,struct MarkupTag *t)
{
    char quote=0;
    unsigned n=0;
    memset(t,0,sizeof(*t));
    if(!strncmp(p,"<!--",4)){
        p=strstr(p+4,"-->");
        return p?p+3:NULL;
    }
    p++;
    if(*p=='/'){t->close=1;p++;}
    while(*p && !mp_space(*p) && *p!='>' && *p!='/'){
        if(n<sizeof(t->name)-1)t->name[n++]=tolower((unsigned char)*p);
        p++;
    }
    t->attrs=p;
    for(;*p;p++){
        if(quote){if(*p==quote)quote=0;}
        else if(*p=='\'' || *p=='"')quote=*p;
        else if(*p=='>'){
            t->empty=p[-1]=='/';
            t->end=p-t->empty;
            return p+1;
        }
    }
    return NULL;
}
static unsigned mp_entity(const char **text)
{
    static const struct {const char *name;unsigned code;} names[]={
        {"amp;",38},{"lt;",60},{"gt;",62},{"quot;",34},{"apos;",39},{"nbsp;",32},
        {"copy;",169},{"reg;",174},{"middot;",183},{"ndash;",45},{"mdash;",45},{NULL,0}};
    const char *p=*text,*first;
    unsigned i,v=0,base=10;
    if(*p=='#'){
        p++;
        if(*p=='x' || *p=='X'){p++;base=16;}
        first=p;
        while(isxdigit((unsigned char)*p)){
            i=isdigit((unsigned char)*p)?*p-'0':tolower((unsigned char)*p)-'a'+10;
            if(i>=base || v>0x10ffff/base)return '&';
            v=v*base+i;p++;
        }
        if(p==first || *p!=';')return '&';
        *text=p+1;return v<=255?v:'?';
    }
    for(i=0;names[i].name;i++){
        size_t n=strlen(names[i].name);
        if(!strncmp(p,names[i].name,n)){*text=p+n;return names[i].code;}
    }
    return '&';
}
static int mp_block(const char *s)
{
    static const char *names[]={"div","p","section","article","main","ul","ol","li","tr",
         "header","footer","hr","blockquote","pre","nav","aside","table","figure",NULL};
    int i;
    for(i=0;names[i];i++)if(!strcmp(s,names[i]))return 1;
    return 0;
}
static char *html_preview(const char *p)
{
    struct MarkupTag tag;
    char hidden[25]="",*out,*w;
    const char *next,*name=tag.name;
    unsigned ch;
    int pre=0,space=0,heading;
    if(strlen(p)>32768)return NULL;
    w=out=malloc(49153);
    if(!out)return NULL;
    while(*p){
        /* Bound colour expansion as well as the original document. */
        if(w-out>49136){free(out);return NULL;}
        /* A comparison in a raw-text element is not a new HTML tag. */
        if(*hidden && (*p!='<' || p[1]!='/')){p++;continue;}
        if(*p=='<' && (isalpha((unsigned char)p[1]) || (p[1] && strchr("/!?",p[1])))){
            next=mp_tag(p,&tag);
            if(!next)break;
            p=next;
            if(*hidden){
                if(tag.close && !strcmp(hidden,name))*hidden=0;
                continue;
            }
            if(!tag.close && !tag.empty && (!strcmp(name,"script") || !strcmp(name,"style") ||
               !strcmp(name,"head") || !strcmp(name,"template") || !strcmp(name,"iframe") ||
               !strcmp(name,"svg"))){strcpy(hidden,name);continue;}
            heading=name[0]=='h' && name[1]>='1' && name[1]<='6' && !name[2];
            if(heading || mp_block(name) || !strcmp(name,"br")){
                if((w>out && w[-1]!='\n') || !strcmp(name,"br"))*w++='\n';
                space=0;
                if(!strcmp(name,"pre"))pre=!tag.close;
                if(tag.close)continue;
                if(heading && w>out)*w++='\n';
                if(heading){memcpy(w,"\033P[79C8FF]",10);w+=10;}
                if(!strcmp(name,"li")){*w++=' ';*w++='-';*w++=' ';}
                if(!strcmp(name,"blockquote")){memcpy(w,"\033P[FFB86C]> ",12);w+=12;}
            }else if(tag.close && (!strcmp(name,"td") || !strcmp(name,"th")))space=1;
            continue;
        }
        ch=(unsigned char)*p++;
        if(ch=='&')ch=mp_entity(&p);
        if(!pre && mp_space((char)ch)){space=w>out && w[-1]!='\n';continue;}
        if(ch=='\r')continue;
        if(space){*w++=' ';space=0;}
        *w++=(ch<32 && ch!='\n' && ch!='\t') || (ch>=127 && ch<160)?' ':(char)ch;
    }
    *w=0;return out;
}
#endif
