#include "native.h"
struct AppProfile app_profile;
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

char *read_text(const char *path, size_t limit)
{
    FILE *f = fopen(path, "rb");
    char *text;
    size_t n;
    if (!f) return NULL;
    text = malloc(limit + 1);
    if (!text) { fclose(f); return NULL; }
    n = fread(text, 1, limit, f);
    if (ferror(f) || fgetc(f) != EOF || memchr(text, 0, n)) {
        fclose(f); free(text); return NULL;
    }
    fclose(f);
    text[n] = 0;
    return text;
}

/* One worker owns one active conversation throughout a job. */
unsigned worker_chat=1;
static const char *task_prompt_override;
void set_task_prompt(const char *text) {task_prompt_override=text;}
char *read_task_prompt(void)
{
    char *copy;
    if(!task_prompt_override)return read_text(TERMIC_PROJECT "task.txt",8192);
    copy=malloc(strlen(task_prompt_override)+1);
    if(copy)strcpy(copy,task_prompt_override);
    return copy;
}

char *read_preference(const char *name, size_t limit)
{
    char path[512], *text;
    if (strcmp(name, "model") && strcmp(name, "api-key") && strcmp(name, "projects-drawer") && strcmp(name, "agents.json") && strcmp(name, "mcp-enabled") && strcmp(name,"pi-root.txt"))
        return NULL;
    if(APP_NAMED){
        if(!strcmp(name,"projects-drawer")){
            if(strlen(app_profile.projects)>limit)return NULL;
            text=malloc(strlen(app_profile.projects)+1);
            if(text)strcpy(text,app_profile.projects);
            return text;
        }
        snprintf(path,sizeof(path),"%s/%s",APP_ENV,name);text=read_text(path,limit);
        if(!text){snprintf(path,sizeof(path),"%s/%s",APP_CONFIG,name);text=read_text(path,limit);}
        return text;
    }
    if (sizeof(TERMIC_ENV) + strlen(name) > sizeof(path)) return NULL;
    strcpy(path, TERMIC_ENV); strcat(path, name);
    text = read_text(path, limit);
    if (!text)
    {
        if (sizeof(TERMIC_CONFIG) + strlen(name) > sizeof(path)) return NULL;
        strcpy(path, TERMIC_CONFIG); strcat(path, name);
        text = read_text(path, limit);
    }
    return text;
}

int replace_source(const char *text)
{
    FILE *f;
    size_t size = strlen(text);
    int ok;
    if (!size || size > SOURCE_LIMIT) return 0;
    f = fopen(TERMIC_PROJECT "main.c.new", "wb");
    if (!f) return 0;
    ok = fwrite(text, 1, size, f) == size;
    if (fclose(f)) ok = 0;
    if (!ok) { remove(TERMIC_PROJECT "main.c.new"); return 0; }
    /* Keep the previous source until the replacement has been written. */
    remove(TERMIC_PROJECT "main.c.bak");
    if (rename(TERMIC_PROJECT "main.c", TERMIC_PROJECT "main.c.bak")) {
        remove(TERMIC_PROJECT "main.c.new"); return 0;
    }
    if (rename(TERMIC_PROJECT "main.c.new", TERMIC_PROJECT "main.c")) {
        rename(TERMIC_PROJECT "main.c.bak", TERMIC_PROJECT "main.c"); return 0;
    }
    return 1;
}
