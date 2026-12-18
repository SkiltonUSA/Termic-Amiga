/* Scratchpad Markdown subset. Preview text is never used as the save buffer. */
#ifndef TERMIC_NOTE_PREVIEW_H
#define TERMIC_NOTE_PREVIEW_H
#include <stdlib.h>
#include <string.h>

static char *note_preview(const char *text)
{
    size_t length=strlen(text),accents=16384/10;
    char *out,*write;
    const char *end,*colour,*line;
    int code=0;
    if(length>32768)return NULL;
    /* Keep room for a colour per line without reserving 10x the note size. */
    write=out=malloc(length+10*accents+1);
    if(!out)return NULL;
    while(*text){
        end=strchr(text,'\n');if(!end)end=text+strlen(text);
        line=text;colour=NULL;
        if(end-line>=3 && !strncmp(line,"```",3)){
            code=!code;text=*end?end+1:end;continue;
        }
        if(code)colour="\033P[8FE3A4]";
        else if(*line=='#'){
            const char *p=line;
            while(p<end && *p=='#' && p-line<6)p++;
            if(p<end && *p==' '){line=p+1;colour="\033P[79C8FF]";}
        }
        else if(end-line>=2 && line[0]=='>' && line[1]==' ')colour="\033P[FFB86C]";
        else if(end-line>=6 && (!strncmp(line,"- [x] ",6) || !strncmp(line,"- [X] ",6))){
            line+=2;colour="\033P[8FE3A4]";
        }
        else if(end-line>=6 && !strncmp(line,"- [ ] ",6)){line+=2;colour="\033P[F2B66D]";}
        if(colour && accents){
            memcpy(write,colour,10);write+=10;accents--;
        }
        for(;line<end;line++){
            unsigned char c=(unsigned char)*line;
            if(c=='\r')continue;
            *write++=(c<32 && c!='\t') || (c>=127 && c<160)?' ':*line;
        }
        text=end;
        if(*text){*write++='\n';text++;}
    }
    *write=0;return out;
}
#endif
