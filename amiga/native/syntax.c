/* Languages: 0 plain text, 1 C, 2 Python, 3 ARexx, 4 Rust. */
#include "syntax.h"
#include <ctype.h>
#include <stdlib.h>
#include <string.h>
static int word(int c)
{
    return isalnum((unsigned char)c) || c == '_';
}
static int keyword(const char *s, size_t n, int language)
{
    static const char *words[] = {
        "auto",     "break",  "case",   "char",     "const",    "continue", "default",  "do",
        "double",   "else",   "enum",   "extern",   "float",    "for",      "goto",     "if",
        "inline",   "int",    "long",   "register", "restrict", "return",   "short",    "signed",
        "sizeof",   "static", "struct", "switch",   "typedef",  "union",    "unsigned", "void",
        "volatile", "while",  "_Bool",  NULL};
    static const char *python[]={"False","None","True","and","as","assert","async","await","break","class","continue","def","del","elif","else","except","finally","for","from","global","if","import","in","is","lambda","nonlocal","not","or","pass","raise","return","try","while","with","yield",NULL};
    static const char *rexx[]={"address","arg","call","do","drop","else","end","exit","if","interpret","iterate","leave","nop","numeric","options","otherwise","parse","procedure","pull","push","queue","return","say","select","signal","then","trace","when",NULL};
    static const char *rust[]={"as","async","await","break","const","continue","crate","dyn","else","enum","extern","false","fn","for","if","impl","in","let","loop","match","mod","move","mut","pub","ref","return","self","Self","static","struct","super","trait","true","type","unsafe","use","where","while",NULL};
    const char **table=language==2?python:language==3?rexx:language==4?rust:words;
    int i;
    for (i = 0; table[i]; i++)
        if(strlen(table[i])==n) {
            size_t j;for(j=0;j<n;j++)if((language==3?tolower((unsigned char)s[j]):s[j])!=table[i][j])break;
            if(j==n)return 1;
        }
    return 0;
}
int syntax_language(const char *path)
{
    const char *ext=path?strrchr(path,'.'):NULL;
    if(!ext)return 0;
    if(!strcmp(ext,".c") || !strcmp(ext,".h"))return 1;
    if(!strcmp(ext,".py"))return 2;
    if(!strcmp(ext,".rs"))return 4;
    if(!strcmp(ext,".rexx") || !strcmp(ext,".rx"))return 3;
    return 0;
}
/* Reserve the original bytes once. Only actual RGB changes spend extra space.
 * TextEditor likes colour, but even a semicolon doesn't need two paint jobs. */
static int syntax_room(char **out,char **w,size_t *extra,size_t n,size_t bytes)
{
    if(*extra < bytes){
        size_t used=(size_t)(*w-*out), growth=n+128;
        char *block=realloc(*out,used+n+growth+1);
        if(!block){free(*out);return 0;}
        *out=block;*w=block+used;*extra=growth;
    }
    *extra-=bytes;
    return 1;
}
char *syntax_colours(const char *text, int csyntax)
{
    /* Bright accents on a black editor surface.
     * RGB escapes let TextEditor own screen pens across show/hide cycles. */
    static const char *colour[] = {"E6EDF3", "FF7B8B", "DDA0FF", "FFB86C",
                                   "8FE3A4", "A6AFBD", "79C8FF"};
    const char *p = text, *end, *q;
    char *out, *w;
    size_t n,extra;
    int kind, first = 1;
    if (!text || (n = strlen(text)) > 32768 || strchr(text, 27))
        return NULL;
    extra=n+128;
    out=malloc(n+extra+11);
    if (!out)
        return NULL;
    w = out;
    memcpy(w, "\033P[E6EDF3]", 10);
    w += 10;
    while (*p)
    {
        end = p + 1;
        kind = 0;
        if (*p == '\n')
        {
            if(!syntax_room(&out,&w,&extra,n,10))return NULL;
            *w++ = *p++;
            memcpy(w, "\033P[E6EDF3]", 10);
            w += 10;
            first = 1;
            continue;
        }
        if (*p == ' ' || *p == '\t' || *p == '\r')
        {
            *w++ = *p++;
            continue;
        }
        if (!csyntax)
        {
            while (*end && *end != '\n')
                end++;
        }
        else if ((csyntax==1 && first && *p=='#') || (csyntax==2 && *p=='#'))
        {
            kind = csyntax==2?5:6;
            while (*end && *end != '\n')
                end++;
        }
        else if ((csyntax==1 || csyntax==4) && p[0] == '/' && p[1] == '/')
        {
            kind = 5;
            while (*end && *end != '\n')
                end++;
        }
        else if (csyntax!=2 && p[0] == '/' && p[1] == '*')
        {
            kind = 5;
            end = p + 2;
            while (*end && !(end[0] == '*' && end[1] == '/'))
                end++;
            if (*end)
                end += 2;
        }
        else if (csyntax==4 && *p=='\'' && (isalpha((unsigned char)p[1]) || p[1]=='_') && p[2]!='\'')
        {
            /* A Rust lifetime is not a quoted string. */
            while(word(*end))end++;
        }
        else if (*p == '"' || *p == '\'')
        {
            kind = 4;
            if(csyntax==2 && p[1]==*p && p[2]==*p) {
                end=p+3;
                while(*end && !(end[0]==*p && end[1]==*p && end[2]==*p)) {
                    if(*end=='\\' && end[1])end++;
                    end++;
                }
                if(*end)end+=3;
            } else while (*end)
            {
                if (*end == '\\' && end[1])
                    end += 2;
                else if (*end++ == *p)
                    break;
            }
        }
        else if (isalpha((unsigned char)*p) || *p == '_')
        {
            while (word(*end))
                end++;
            if (keyword(p, end - p, csyntax))
                kind = 1;
            else
            {
                q = end;
                while (isspace((unsigned char)*q))
                    q++;
                if (*q == '(')
                    kind = 2;
            }
        }
        else if (isdigit((unsigned char)*p))
        {
            kind = 3;
            while (word(*end) || *end == '.')
                end++;
        }
        first = 0;
        if(!kind){
            memcpy(w,p,end-p);w+=end-p;p=end;
            continue;
        }
        /* Colour is reset at each newline by TextEditor, including in comments. */
        do
        {
            if(!syntax_room(&out,&w,&extra,n,20))return NULL;
            memcpy(w, "\033P[", 3);
            w += 3;
            memcpy(w, colour[kind], 6);
            w += 6;
            *w++ = ']';
            while (p < end && *p != '\n')
                *w++ = *p++;
            memcpy(w, "\033P[E6EDF3]", 10);
            w += 10;
            if (p < end && *p == '\n')
            {
                *w++ = *p++;
                first = 1;
            }
        } while (p < end);
    }
    *w = 0;
    return out;
}

void activity_clear(struct ActivityView *v)
{
    free(v->agent); free(v->log);
    memset(v, 0, sizeof(*v));
}
static int activity_prefix(const char *old, const char *text)
{
    return old && strlen(text) >= strlen(old) && !strncmp(old, text, strlen(old));
}
static char *activity_copy(const char *s)
{
    char *p = malloc(strlen(s) + 1);
    if (p) strcpy(p, s);
    return p;
}
char *activity_update(struct ActivityView *v, const char *agent, const char *log, int *replace)
{
    const char *parts[2], *p, *colour;
    char *a, *l, *out, *w;
    size_t size = 64;
    int i, kind, reset;
    if (!agent || !log || strlen(agent) > 262144 || strlen(log) > 262144) return NULL;
    if(v->agent && v->log && !strcmp(v->agent,agent) && !strcmp(v->log,log)){
        *replace=0;return activity_copy("");
    }
    reset = !activity_prefix(v->agent, agent) || !activity_prefix(v->log, log) || v->bytes > 4194304UL;
    parts[0] = agent + (reset ? 0 : strlen(v->agent));
    parts[1] = log + (reset ? 0 : strlen(v->log));
    for (i = 0; i < 2; i++) {
        size += strlen(parts[i]) + 40;
        for (p = parts[i]; *p; p++) if (*p == '\n') size += 10;
    }
    out = malloc(size); a = activity_copy(agent); l = activity_copy(log);
    if (!out || !a || !l) { free(out); free(a); free(l); return NULL; }
    w = out; kind = reset ? 0 : v->kind;
    for (i = 0; i < 2; i++) {
        p = parts[i]; if (!*p) continue;
        colour = i ? "\033P[FFCC80]" : "\033P[8BD5FF]";
        memcpy(w, colour, 10); w += 10;
        if (kind != i + 1) {
            const char *label = i ? "[Log]\n" : "[Agent]\n";
            if (kind) { *w++ = '\n'; memcpy(w, colour, 10); w += 10; }
            while (*label) *w++ = *label++;
            memcpy(w, colour, 10); w += 10;
        }
        while (*p) {
            *w++ = *p == 27 ? '?' : *p;
            if (*p++ == '\n') { memcpy(w, colour, 10); w += 10; }
        }
        kind = i + 1;
    }
    *w = 0;
    free(v->agent); free(v->log); v->agent = a; v->log = l;
    v->kind = kind; v->bytes = (reset ? 0 : v->bytes) + (w - out);
    *replace = reset;
    return out;
}
