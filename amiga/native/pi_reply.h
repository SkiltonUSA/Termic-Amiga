#ifndef TERMIC_PI_REPLY_H
#define TERMIC_PI_REPLY_H
#include "vendor/cJSON.h"
#include <string.h>
/* cJSON expands JSON escapes to UTF-8; Amiga consoles use Latin-1. Convert
 * complete codepoints and replace characters outside the console repertoire. */
static void pi_console_text(char *text)
{
    unsigned char *in=(unsigned char *)text,*out=in;unsigned value,n,i;
    while(*in) {
        if(*in<128){*out++=*in++;continue;}
        if(*in>=0xc2 && *in<=0xdf){n=2;value=*in&31;}
        else if(*in>=0xe0 && *in<=0xef){n=3;value=*in&15;}
        else if(*in>=0xf0 && *in<=0xf4){n=4;value=*in&7;}
        else {*out++='?';in++;continue;}
        for(i=1;i<n && in[i]>=0x80 && in[i]<=0xbf;i++)value=(value<<6)|(in[i]&63);
        if(i!=n){*out++='?';in++;continue;}
        *out++=(value>=128 && value<=255 && n==2)?value:'?';in+=n;
    }
    *out=0;
}
/* -1 means not a completion receipt: retain the native job's reservation. */
static int pi_reply(cJSON *reply,const char *id,char **text)
{
    cJSON *v=cJSON_GetObjectItem(reply,"protocol"),*identity=cJSON_GetObjectItem(reply,"id");
    cJSON *status=cJSON_GetObjectItem(reply,"status"),*body=cJSON_GetObjectItem(reply,"text");
    *text=NULL;
    if(!cJSON_IsObject(reply) || !cJSON_IsNumber(v) || v->valuedouble!=1 ||
       !cJSON_IsString(identity) || strcmp(identity->valuestring,id) ||
       !cJSON_IsString(status) || !cJSON_IsString(body))return -1;
    if(strcmp(status->valuestring,"completed") && strcmp(status->valuestring,"failed") &&
       strcmp(status->valuestring,"cancelled") && strcmp(status->valuestring,"interrupted"))return -1;
    *text=body->valuestring;pi_console_text(*text);
    return strcmp(status->valuestring,"completed")?20:0;
}
#endif
