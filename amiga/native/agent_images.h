/* User-selected images stay in the task, outside editable agent sources. */
#ifndef TERMIC_AGENT_IMAGES_H
#define TERMIC_AGENT_IMAGES_H
#include "native.h"
#include "workspace.h"
#include "vendor/cJSON.h"
#include <stdio.h>
#include <errno.h>
#include <stdlib.h>
#include <string.h>
#define ATTACH_LIMIT 524288UL
struct AgentImage {unsigned long size,crc;unsigned width,height;int png;};
static unsigned long attachment_be(const unsigned char *p,int n)
{unsigned long v=0;while(n--)v=(v<<8)|*p++;return v;}
static int attachment_info(const unsigned char *data,unsigned long n,struct AgentImage *info)
{
    unsigned long pos=2,len,crc=0xffffffffUL,i;int marker,k,found=0;
    memset(info,0,sizeof(*info));if(n<12 || n>ATTACH_LIMIT)return 0;
    if(n>=33 && !memcmp(data,"\211PNG\r\n\032\n",8) && attachment_be(data+8,4)==13 && !memcmp(data+12,"IHDR",4)) {
        unsigned long w=attachment_be(data+16,4),h=attachment_be(data+20,4);
        if(!w || !h || w>4096 || h>4096 || w*h>4194304UL)return 0;
        info->width=(unsigned)w;info->height=(unsigned)h;info->png=1;found=1;
    } else if(data[0]==255 && data[1]==216 && data[n-2]==255 && data[n-1]==217) {
        while(pos+4<n && !found) {
            if(data[pos++]!=255)return 0;while(pos<n && data[pos]==255)pos++;
            if(pos>=n)return 0;marker=data[pos++];if(marker==217 || marker==218)return 0;
            if(marker==1 || (marker>=208 && marker<=215))continue;
            if(pos+2>n)return 0;len=attachment_be(data+pos,2);if(len<2 || len>n-pos)return 0;
            if((marker>=192 && marker<=195) || (marker>=197 && marker<=199) ||
               (marker>=201 && marker<=203) || (marker>=205 && marker<=207)) {
                if(len<8)return 0;info->height=(unsigned)attachment_be(data+pos+3,2);info->width=(unsigned)attachment_be(data+pos+5,2);found=1;
            }
            pos+=len;
        }
    }
    if(!found || !info->width || !info->height || info->width>4096 || info->height>4096 ||
       (unsigned long)info->width*info->height>4194304UL)return 0;
    for(i=0;i<n;i++){crc^=data[i];for(k=0;k<8;k++)crc=(crc>>1)^((crc&1)?0xedb88320UL:0);}
    info->size=n;info->crc=(crc^0xffffffffUL)&0xffffffffUL;return 1;
}
static unsigned char *attachment_read(const char *path,struct AgentImage *info)
{
    FILE *f=fopen(path,"rb");unsigned char *data;size_t n;int ok;
    if(!f)return NULL;data=malloc(ATTACH_LIMIT);if(!data){fclose(f);return NULL;}
    n=fread(data,1,ATTACH_LIMIT,f);ok=fgetc(f)==EOF && !ferror(f);fclose(f);
    if(!ok || !attachment_info(data,(unsigned long)n,info)){free(data);return NULL;}return data;
}
static int attachment_name(const char *s)
{
    int i;if(!s || strlen(s)!=14 || strncmp(s,"image-",6) || (strcmp(s+10,".png") && strcmp(s+10,".jpg")))return 0;
    for(i=6;i<10;i++)if(s[i]<'0' || s[i]>'9')return 0;return 1;
}
static int attachment_path(char *out,const char *root,const char *name)
{
    size_t n=strlen(root);if(n+strlen(name)+2>=512)return 0;
    sprintf(out,"%s%s%s",root,n && root[n-1]!='/' && root[n-1]!=':'?"/":"",name);return 1;
}
static cJSON *attachments_load(const char *root)
{
    char path[512],*text;cJSON *list,*item,*other;FILE *f;
    if(!attachment_path(path,root,".agent-images.json"))return NULL;
    f=fopen(path,"rb");if(!f) {
#if defined(__VBCC__) || defined(__AMIGA__)
        BPTR l=Lock((STRPTR)path,ACCESS_READ);LONG error;
        if(l){UnLock(l);return NULL;}error=IoErr();
        return error==ERROR_OBJECT_NOT_FOUND?cJSON_CreateArray():NULL;
#else
        return errno==ENOENT?cJSON_CreateArray():NULL;
#endif
    }
    fclose(f);text=read_text(path,1024);list=text?cJSON_ParseWithOpts(text,NULL,1):NULL;free(text);
    if(!cJSON_IsArray(list) || cJSON_GetArraySize(list)>2)goto bad;
    cJSON_ArrayForEach(item,list) {
        if(!cJSON_IsString(item) || !attachment_name(item->valuestring))goto bad;
        for(other=list->child;other!=item;other=other->next)if(!strcmp(other->valuestring,item->valuestring))goto bad;
    }
    return list;
bad:cJSON_Delete(list);return NULL;
}
static cJSON *attachments_request(const char *root,cJSON *list)
{
    cJSON *items=cJSON_CreateArray(),*item,*row;char relative[48],path[512],crc[9];struct AgentImage info;unsigned char *data;
    if(!items)return NULL;
    cJSON_ArrayForEach(item,list) {
        sprintf(relative,".attachments/%s",item->valuestring);
        if(!attachment_path(path,root,relative))goto bad;
        data=attachment_read(path,&info);if(!data)goto bad;free(data);
        if(strcmp(item->valuestring+10,info.png?".png":".jpg"))goto bad;
        row=cJSON_CreateObject();if(!row)goto bad;cJSON_AddItemToArray(items,row);
        sprintf(crc,"%08lx",info.crc);cJSON_AddStringToObject(row,"name",item->valuestring);
        cJSON_AddNumberToObject(row,"size",info.size);cJSON_AddStringToObject(row,"crc32",crc);
        cJSON_AddStringToObject(row,"type",info.png?"image/png":"image/jpeg");
    }
    return items;
bad:cJSON_Delete(items);return NULL;
}
#endif
