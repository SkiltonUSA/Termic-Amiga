/* Studio313, Dominic Skilton - 17 December 2026
 * - Keep the original task history in slot one.
 * - Resolve other conversations from fixed names, never user-supplied paths.
 * Licence AGPL-3.0-or-later. */
#ifndef TERMIC_CONVERSATION_H
#define TERMIC_CONVERSATION_H
#include <stdio.h>
#include <string.h>
#include <errno.h>
#if defined(__VBCC__) || defined(__AMIGA__)
#include <dos/dos.h>
#include <proto/dos.h>
#endif
#define CHAT_COUNT 4
extern unsigned worker_chat;
static inline const char *chat_prefix(unsigned slot)
{
    static const char *prefix[]={"", ".chat2/", ".chat3/", ".chat4/"};
    return slot>=1 && slot<=CHAT_COUNT ? prefix[slot-1] : NULL;
}
static inline int chat_file(char *out,size_t size,const char *root,unsigned slot,const char *file)
{
    int n;
    if(!chat_prefix(slot))return 0;
    n=snprintf(out,size,"%s%s%s%s",root,*root && root[strlen(root)-1]!=':'?"/":"",
               chat_prefix(slot),file);
    return n>=0 && (size_t)n<size;
}
static inline unsigned chat_read(const char *root)
{
    char path[512];int c,ok;FILE *f;
    if(!chat_file(path,sizeof(path),root,1,".conversation"))return 0;
#if defined(__VBCC__) || defined(__AMIGA__)
    {BPTR lock=Lock((STRPTR)path,ACCESS_READ);
     if(!lock)return IoErr()==ERROR_OBJECT_NOT_FOUND?1:0;
     UnLock(lock);}
#endif
    f=fopen(path,"rb");
    if(!f){
#if defined(__VBCC__) || defined(__AMIGA__)
        return 0;
#else
        return errno==ENOENT?1:0;
#endif
    }
    c=fgetc(f);ok=c>='1' && c<'1'+CHAT_COUNT && fgetc(f)==EOF && !ferror(f);
    fclose(f);
    return ok?(unsigned)(c-'0'):0;
}
static inline const char *chat_transcript(unsigned slot)
{
    static const char *names[]={"transcript.txt",".chat2/transcript.txt",
                                ".chat3/transcript.txt",".chat4/transcript.txt"};
    return slot>=1 && slot<=CHAT_COUNT?names[slot-1]:NULL;
}
#endif
