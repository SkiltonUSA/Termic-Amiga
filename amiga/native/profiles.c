#include "profiles.h"
#include "native.h"
#include "workspace.h"
#include "vendor/cJSON.h"
#include <ctype.h>
#include <errno.h>
#if defined(__AMIGA__) || defined(__VBCC__)
#include <proto/dos.h>
#endif
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static void init(struct AgentProfile *p, const char *id, const char *name, int kind)
{
    memset(p, 0, sizeof(*p));
    strcpy(p->id, id);
    strcpy(p->name, name);
    p->kind = kind;
    p->visible = 1;
    p->resume = 1;
    p->steps = 8;
    p->tokens = 4096;
    p->usage = 1;
}
void profiles_defaults(struct AgentProfiles *p)
{
    memset(p, 0, sizeof(*p));
    p->count = 3;
    p->next_id = 1;
    init(&p->items[0], "openai", "OpenAI API", 0);
    init(&p->items[1], "shell", "Amiga CLI", 2);
    strcpy(p->items[1].command, "C:NewShell");
    init(&p->items[2], PROFILE_DEFAULT, "Tiny 2.1", PROFILE_TINY);
    strcpy(p->items[2].model, "tiny-2.1");
    strcpy(p->items[2].command, "Termic:Tools/Tiny/tiny68k");
    p->items[2].readonly = 1; p->items[2].resume = p->items[2].usage = 0;
}
int profile_builtin(const struct AgentProfile *p)
{
    return !strcmp(p->id, "openai") || !strcmp(p->id, "shell") || !strcmp(p->id, PROFILE_DEFAULT);
}
static int single(const char *s)
{
    while (*s)
    {
        if ((unsigned char)*s < 32 || (unsigned char)*s == 127)
            return 0;
        s++;
    }
    return 1;
}
int profile_is_relay(int kind) { return kind >= 5 && kind <= 7; }
const char *profile_effort(int effort)
{
    static const char *values[]={"","low","medium","high","xhigh","max","ultra"};
    return effort>=0 && effort<=6?values[effort]:"";
}
const char *profile_provider(int kind)
{
    return kind == 6 ? "claude" : kind == 7 ? "cursor" : "codex";
}
void profile_session(const struct AgentProfile *p, char *out)
{
    if (!strcmp(p->id, "openai")) strcpy(out, "session.txt");
    else if (p->kind == 6 || p->kind == 7) sprintf(out, "session-%d-%s.txt", p->kind, p->id);
    else sprintf(out, "session-%s.txt", p->id);
    if (*p->route || strlen(out) > 26) {
        /* Leave room for .new/.bak on 30-character filesystems. FNV-1a
         * uses explicit 32-bit halves so host and 68k generate the same key. */
        unsigned long hi = 0xcbf29ce4UL, lo = 0x84222325UL, a, b;
        char key[66];
        const unsigned char *id=(const unsigned char *)key;
        snprintf(key,sizeof(key),"%s%s%s",p->id,*p->route?"@":"",p->route);
        while (*id) {
            lo ^= *id++;
            a = (lo & 0xffffUL) * 435UL;
            b = (lo >> 16) * 435UL + (a >> 16);
            hi = (hi * 435UL + (lo << 8) + (b >> 16)) & 0xffffffffUL;
            lo = ((b << 16) | (a & 0xffffUL)) & 0xffffffffUL;
        }
        sprintf(out, "s%d-%08lx%08lx.txt", p->kind, hi, lo);
    }
}
int profile_hook_valid(const char *path)
{
    const char *p,*ext;if(!path)return 0;if(!*path)return 1;
    if(!agent_source_name(path))return 0;
    for(p=path;*p;p++)if((unsigned char)*p>126)return 0;
    ext=strrchr(path,'.');return ext && (!strcmp(ext,".rexx") || !strcmp(ext,".rx") || !strcmp(ext,".py"));
}
int profile_valid(const struct AgentProfile *p)
{
    const char *s = p->id, *e;
    if (!*s || !*p->name || p->kind < 0 || p->kind > PROFILE_TINY || p->steps < 1 || p->steps > 32 ||
        p->tokens < 256 || p->tokens > 16384 || p->visible < 0 || p->visible > 1 ||
        p->readonly < 0 || p->readonly > 1 || p->resume < 0 || p->resume > 1 || p->usage < 0 ||
        p->usage > 1 || p->advice<0 || p->advice>1 || (p->advice && p->kind!=5 && p->kind!=6) || p->fork<0 || p->fork>1 || (p->fork && p->kind!=5 && p->kind!=6) || p->effort < 0 || p->effort > 6 ||
        (p->effort && p->kind!=5 && p->kind!=6) || (p->kind==6 && p->effort>5))
        return 0;
    while (*s)
    {
        if (!isalnum((unsigned char)*s) && *s != '-' && *s != '_')
            return 0;
        s++;
    }
    if(*p->route && (!profile_is_relay(p->kind) ||
       strspn(p->route,"abcdefghijklmnopqrstuvwxyz0123456789_-")!=strlen(p->route)))return 0;
    if(!profile_hook_valid(p->before_hook) || !profile_hook_valid(p->after_hook))return 0;
    if (!single(p->name) || !single(p->model) || !single(p->command) || !single(p->args) ||
        !single(p->yolo) || !single(p->resume_args) || strpbrk(p->command, "\"*`$;<>|"))
        return 0;
    for (s = p->model; *s; s++)
        if (isspace((unsigned char)*s))
            return 0;
    for(s=p->instructions;*s;s++)if(((unsigned char)*s<32 && *s!='\n' && *s!='\t') || (unsigned char)*s==127)return 0;
    /* One NAME=value per line; values never become shell source. */
    for (s = p->env; *s; s = *e ? e + 1 : e)
    {
        const char *eq;
        e = strchr(s, '\n');
        if (!e)
            e = s + strlen(s);
        if (e == s)
            continue;
        eq = memchr(s, '=', e - s);
        if (!eq || eq == s || !(isalpha((unsigned char)*s) || *s == '_'))
            return 0;
        while (s < eq)
        {
            if (!isalnum((unsigned char)*s) && *s != '_')
                return 0;
            s++;
        }
        while (++s < e)
            if ((unsigned char)*s < 32 || (unsigned char)*s == 127)
                return 0;
    }
    return 1;
}
/* Presets preserve identity, model and credentials. */
int profile_preset(struct AgentProfile *p,int preset)
{
 if(!p || preset<0 || preset>2 || (p->kind!=0 && p->kind!=5 && p->kind!=6))return 0;
 p->readonly=preset==0;p->steps=preset==0?8:preset==1?16:32;p->resume=1;
 p->effort=p->kind==0?0:preset==0?1:preset==1?2:3;
 return 1;
}
char *profile_instructions(const struct AgentProfile *p,const char *base)
{
 const char *extra=(p->kind==0 || profile_is_relay(p->kind))?p->instructions:"";
 size_t n=strlen(base)+strlen(extra)+80;char *text=malloc(n);
 if(text)snprintf(text,n,"%s%s%s",base,*extra?"\nProfile defaults (current task takes precedence):\n":"",extra);
 return text;
}
int profile_find(const struct AgentProfiles *p, const char *id)
{
    int i;
    for (i = 0; i < p->count; i++)
        if (!strcmp(id, p->items[i].id))
            return i;
    return -1;
}
int profile_add(struct AgentProfiles *p, int kind, int copy)
{
    char id[32];
    int n = p->next_id, i = p->count;
    if (i >= PROFILE_MAX)
        return -1;
    do
    {
        sprintf(id, "custom-%d", n++);
    } while (profile_find(p, id) >= 0);
    if (copy >= 0 && copy < p->count)
    {
        p->items[i] = p->items[copy];
        strcpy(p->items[i].id, id);
    }
    else
        init(&p->items[i], id,
             kind == 0   ? "New API agent"
             : kind == 1 ? "New Amiga CLI"
                         : kind == 2 ? "New CLI"
             : kind == PROFILE_TINY ? "Tiny 2.1" : kind == 3 ? "New ARexx script" : kind == 4 ? "New MicroPython script" : kind == 6 ? "Claude on Mac" : kind == 7 ? "Cursor on Mac" : "Codex on Mac",
             kind);
    if (copy < 0) {
        if (kind == PROFILE_TINY) {
            strcpy(p->items[i].model,"tiny-2.1");
            strcpy(p->items[i].command,"Termic:Tools/Tiny/tiny68k");
            p->items[i].readonly=1;p->items[i].resume=p->items[i].usage=0;
        }
        if (kind == 2) strcpy(p->items[i].command, "C:NewShell");
        if (kind == 3) { strcpy(p->items[i].command, "SYS:Rexxc/RX"); strcpy(p->items[i].args, "Termic:Examples/hello.rexx"); }
        if (kind == 4) { strcpy(p->items[i].command, "Termic:Tools/MicroPython/micropython"); strcpy(p->items[i].args, "Termic:Examples/hello.py"); }
    }
    p->next_id = n;
    p->count++;
    return i;
}
int profile_remove(struct AgentProfiles *p, int index)
{
    if (index < 0 || index >= p->count || profile_builtin(&p->items[index]))
        return 0;
    memmove(p->items + index, p->items + index + 1,
            (p->count - index - 1) * sizeof(p->items[0]));
    p->count--;
    return 1;
}
#define STR_FIELDS(X) X(id) X(name) X(model) X(command) X(args) X(yolo) X(resume_args) X(env)
#define INT_FIELDS(X) X(kind) X(visible) X(readonly) X(resume) X(steps) X(tokens) X(usage)
int profiles_parse(struct AgentProfiles *p, const char *json)
{
    cJSON *root = cJSON_Parse(json), *list, *v, *row;
    struct AgentProfiles *tmp = calloc(1, sizeof(*tmp));
    int ok = 0, i = 0;
    if (!tmp || !cJSON_IsObject(root))
        goto done;
    v = cJSON_GetObjectItemCaseSensitive(root, "version");
    if (!cJSON_IsNumber(v) || v->valuedouble != 1)
        goto done;
    v = cJSON_GetObjectItemCaseSensitive(root, "next_id");
    if (!cJSON_IsNumber(v) || v->valuedouble != v->valueint || v->valueint < 1 ||
        v->valueint > 1000000000)
        goto done;
    tmp->next_id = v->valueint;
    list = cJSON_GetObjectItemCaseSensitive(root, "profiles");
    if (!cJSON_IsArray(list) || cJSON_GetArraySize(list) < 2 ||
        cJSON_GetArraySize(list) > PROFILE_MAX)
        goto done;
    cJSON_ArrayForEach(row, list)
    {
        struct AgentProfile *a = &tmp->items[i];
        if (!cJSON_IsObject(row))
            goto done;
#define READSTR(f)                                                                             \
    v = cJSON_GetObjectItemCaseSensitive(row, #f);                                             \
    if (!cJSON_IsString(v) || strlen(v->valuestring) >= sizeof(a->f))                          \
        goto done;                                                                             \
    strcpy(a->f, v->valuestring);
        STR_FIELDS(READSTR)
#undef READSTR
#define READINT(f)                                                                             \
    v = cJSON_GetObjectItemCaseSensitive(row, #f);                                             \
    if (!cJSON_IsNumber(v) || v->valuedouble != v->valueint)                                   \
        goto done;                                                                             \
    a->f = v->valueint;
        INT_FIELDS(READINT)
#undef READINT
        /* Optional fields preserve old registries. */
        v=cJSON_GetObjectItemCaseSensitive(row,"route");
        if(v){if(!cJSON_IsString(v) || strlen(v->valuestring)>=sizeof(a->route))goto done;strcpy(a->route,v->valuestring);}
        v=cJSON_GetObjectItemCaseSensitive(row,"instructions");
        if(v) {
            if(!cJSON_IsString(v) || strlen(v->valuestring)>=sizeof(a->instructions))goto done;
            strcpy(a->instructions,v->valuestring);
        }
        v=cJSON_GetObjectItemCaseSensitive(row,"before_hook");
        if(v){if(!cJSON_IsString(v) || strlen(v->valuestring)>=sizeof(a->before_hook))goto done;strcpy(a->before_hook,v->valuestring);}
        v=cJSON_GetObjectItemCaseSensitive(row,"after_hook");
        if(v){if(!cJSON_IsString(v) || strlen(v->valuestring)>=sizeof(a->after_hook))goto done;strcpy(a->after_hook,v->valuestring);}
        v=cJSON_GetObjectItemCaseSensitive(row,"advice");
        if(v){if(!cJSON_IsNumber(v) || v->valuedouble!=v->valueint)goto done;a->advice=v->valueint;}
        v=cJSON_GetObjectItemCaseSensitive(row,"fork");
        if(v){if(!cJSON_IsNumber(v) || v->valuedouble!=v->valueint)goto done;a->fork=v->valueint;}
        /* Missing in older registries: retain the provider's default. */
        v = cJSON_GetObjectItemCaseSensitive(row, "effort");
        if(v) {
            if(!cJSON_IsNumber(v) || v->valuedouble!=v->valueint)goto done;
            a->effort=v->valueint;
        }
        if (!profile_valid(a) || profile_find(tmp, a->id) >= 0)
            goto done;
        tmp->count = ++i;
    }
    i = profile_find(tmp, "openai");
    if (i < 0 || tmp->items[i].kind != 0)
        goto done;
    i = profile_find(tmp, "shell");
    if (i < 0 || tmp->items[i].kind != 2)
        goto done;
    i = profile_find(tmp, PROFILE_DEFAULT);
    if (i >= 0 && tmp->items[i].kind != PROFILE_TINY) goto done;
    *p = *tmp;
    ok = 1;
done:
    free(tmp);
    cJSON_Delete(root);
    return ok;
}
char *profiles_json(const struct AgentProfiles *p)
{
    cJSON *r = cJSON_CreateObject(), *list = cJSON_CreateArray();
    char *text;
    int i;
    if (!r || !list)
    {
        cJSON_Delete(r);
        cJSON_Delete(list);
        return NULL;
    }
    cJSON_AddNumberToObject(r, "version", 1);
    cJSON_AddNumberToObject(r, "next_id", p->next_id);
    cJSON_AddItemToObject(r, "profiles", list);
    for (i = 0; i < p->count; i++)
    {
        const struct AgentProfile *a = &p->items[i];
        cJSON *row = cJSON_CreateObject();
        if (!profile_valid(a) || !row)
        {
            cJSON_Delete(row);
            cJSON_Delete(r);
            return NULL;
        }
#define WRITESTR(f) cJSON_AddStringToObject(row, #f, a->f);
        STR_FIELDS(WRITESTR)
        cJSON_AddStringToObject(row,"route",a->route);
        cJSON_AddNumberToObject(row, "effort", a->effort);
        cJSON_AddNumberToObject(row,"fork",a->fork);
        cJSON_AddNumberToObject(row,"advice",a->advice);
        cJSON_AddStringToObject(row,"instructions",a->instructions);
        cJSON_AddStringToObject(row,"before_hook",a->before_hook);
        cJSON_AddStringToObject(row,"after_hook",a->after_hook);
#undef WRITESTR
#define WRITEINT(f) cJSON_AddNumberToObject(row, #f, a->f);
        INT_FIELDS(WRITEINT)
#undef WRITEINT
        cJSON_AddItemToArray(list, row);
    }
    text = cJSON_PrintUnformatted(r);
    cJSON_Delete(r);
    return text;
}
int profiles_load(struct AgentProfiles *p)
{
    char *s = read_preference("agents.json", PROFILE_LIMIT);
    int ok;
    profiles_defaults(p);
    if (!s)
        return 1;
    ok = profiles_parse(p, s);
    free(s);
    if (ok) {
        int cli = profile_find(p, "shell");
        if(profile_find(p,PROFILE_DEFAULT)<0 && p->count<PROFILE_MAX) {
            struct AgentProfile *a=&p->items[p->count++];
            init(a,PROFILE_DEFAULT,"Tiny 2.1",PROFILE_TINY);
            strcpy(a->model,"tiny-2.1");strcpy(a->command,"Termic:Tools/Tiny/tiny68k");
            a->readonly=1;a->resume=a->usage=0;
        }
        if (cli >= 0 && !strcmp(p->items[cli].name, "Amiga Shell"))
            strcpy(p->items[cli].name, "Amiga CLI");
    }
    return ok;
}
char *profile_key(const struct AgentProfile *p)
{
    char path[512], *s;
    if (!profile_valid(p))
        return NULL;
    if (!strcmp(p->id, "openai"))
        return read_preference("api-key", 512);
    if(APP_NAMED)snprintf(path,sizeof(path),"%s/key-%s",APP_ENV,p->id);
    else sprintf(path, TERMIC_ENV "key-%s", p->id);
    s = read_text(path, 512);
    if (!s)
    {
        if(APP_NAMED)snprintf(path,sizeof(path),"%s/key-%s",APP_CONFIG,p->id);
        else sprintf(path, TERMIC_CONFIG "key-%s", p->id);
        s = read_text(path, 512);
    }
    return s;
}
static char selected_override[32];
void profile_select_override(const char *id)
{
    *selected_override=0;
    if(id && strlen(id)<sizeof(selected_override))strcpy(selected_override,id);
}
int profile_workspace_model(struct AgentProfile *p)
{
    char *raw,old[128];
    cJSON *root,*id,*model;int ok=1;
#if defined(__AMIGA__) || defined(__VBCC__)
    BPTR probe=Lock((STRPTR)TERMIC_PROJECT ".agent-model.json",ACCESS_READ);
    if(!probe)return IoErr()==ERROR_OBJECT_NOT_FOUND;
    UnLock(probe);
#else
    FILE *probe=fopen(TERMIC_PROJECT ".agent-model.json","rb");
    if(!probe)return errno==ENOENT;
    fclose(probe);
#endif
    raw=read_text(TERMIC_PROJECT ".agent-model.json",512);
    if(!raw)return 0;
    root=cJSON_Parse(raw);free(raw);
    id=cJSON_GetObjectItem(root,"profile");model=cJSON_GetObjectItem(root,"model");
    if(!cJSON_IsString(id) || !cJSON_IsString(model))ok=0;
    else if(!strcmp(id->valuestring,p->id)) {
        if(strlen(model->valuestring)>=sizeof(p->model))ok=0;
        else {
            strcpy(old,p->model);strcpy(p->model,model->valuestring);
            if(!profile_valid(p) || (p->kind==PROFILE_TINY && strcmp(p->model,"tiny-2.1"))) {
                strcpy(p->model,old);ok=0;
            }
        }
    }
    cJSON_Delete(root);return ok;
}
int profile_selected(struct AgentProfiles *p)
{
    char *id=NULL;int i;
    if(*selected_override)i=profile_find(p,selected_override);
    else {
        id=read_text(TERMIC_PROJECT "agent-profile",31);
        if(id)id[strcspn(id,"\r\n")]=0;
        i=profile_find(p,id?id:PROFILE_DEFAULT);free(id);
    }
    if(i>=0 && !profile_workspace_model(&p->items[i]))return -1;
    return i;
}
int profile_command(const struct AgentProfile *p, int yolo, int resume, char *out,
                    unsigned size)
{
    int n;
    if (!profile_valid(p) || (p->kind == 0 || p->kind == PROFILE_TINY || profile_is_relay(p->kind)) || !*p->command)
        return 0;
    n = snprintf(out, size, "\"%s\" %s %s %s", p->command, p->args, yolo ? p->yolo : "",
                 resume ? p->resume_args : "");
    return n >= 0 && (unsigned)n < size;
}
int script_command(int kind, const char *args, char *out, unsigned size)
{
    int n;
    const char *runtime = kind == 3 ? "SYS:Rexxc/RX" : "Termic:Tools/MicroPython/micropython";
    if ((kind != 3 && kind != 4) || !args || !*args || !single(args))
        return 0;
    n = snprintf(out, size, "\"%s\" %s", runtime, args);
    return n >= 0 && (unsigned)n < size;
}
