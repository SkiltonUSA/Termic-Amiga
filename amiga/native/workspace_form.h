#ifndef TERMIC_WORKSPACE_FORM_H
#define TERMIC_WORKSPACE_FORM_H
#include <string.h>
#include <ctype.h>
/* Accept only a GitHub repository, never a command, credential or web subpage. */
static int workspace_repository(const char *input,char *out,unsigned size)
{
    const char *s=input,*slash;unsigned n,i,left,right;
    while(*s==' ' || *s=='\t')s++;
    n=strlen(s);while(n && (s[n-1]==' ' || s[n-1]=='\t'))n--;
    *out=0;if(!n)return 1;
    if(n>19 && !strncmp(s,"https://github.com/",19)){s+=19;n-=19;}
    if(n && s[n-1]=='/')n--;
    if(n>4 && !strncmp(s+n-4,".git",4))n-=4;
    if(!n || n>=size)return 0;
    slash=memchr(s,'/',n);if(!slash)return 0;
    left=slash-s;right=n-left-1;
    if(!left || left>100 || !right || right>100 || s[0]=='.' || slash[1]=='.')return 0;
    for(i=0;i<n;i++)if(s+i!=slash && !((s[i]>='a' && s[i]<='z') ||
        (s[i]>='A' && s[i]<='Z') || (s[i]>='0' && s[i]<='9') ||
        s[i]=='-' || s[i]=='_' || s[i]=='.'))return 0;
    memcpy(out,s,n);out[n]=0;return 1;
}
static int workspace_title_valid(const char *title)
{
    unsigned n=0;int visible=0;
    for(;*title;title++,n++) {
        if((unsigned char)*title<32 || (unsigned char)*title==127)return 0;
        if(*title!=' ')visible=1;
    }
    return visible && n<=119;
}
/* Human titles are independent of filesystem names. Keep room for suffixes. */
static void workspace_slug(const char *title,char *slug)
{
    unsigned n=0;int gap=0;
    for(;*title && n<22;title++) {
        unsigned char c=(unsigned char)*title;
        if((c>='a' && c<='z') || (c>='A' && c<='Z') || (c>='0' && c<='9')) {
            if(gap && n && n<21)slug[n++]='-';gap=0;
            slug[n++]=(char)tolower(c);
        } else gap=1;
    }
    slug[n]=0;if(!n)strcpy(slug,"workspace");
    /* Tasks is the reserved child container, not a user workspace. */
    if(!strcmp(slug,"tasks"))strcpy(slug,"workspace-tasks");
}
#endif
