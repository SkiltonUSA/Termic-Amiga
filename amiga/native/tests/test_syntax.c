#include "syntax.h"
#include <assert.h>
#include <stdlib.h>
#include <string.h>
static void roundtrip(const char *s)
{
    char *v = syntax_colours(s, 1), *p = v, *out = malloc(strlen(s) + 1), *w = out;
    assert(v && out);
    while (*p)
    {
        if (*p == 27)
        {
            p = strchr(p, ']');
            assert(p);
            p++;
        }
        else
            *w++ = *p++;
    }
    *w = 0;
    assert(!strcmp(s, out));
    free(v);
    free(out);
}
int main(void)
{
    char *s, *v;
    roundtrip("");
    roundtrip("int main(void) { return 42; }\n");
    roundtrip("/* comment\ncontinued */\n#define FOO(x) (x)\nchar *s=\"a\\\"b\"; // end\n");
    roundtrip("char c='\\\'';\n/* unterminated");
    v = syntax_colours("int f(void) {return 42;} // comment\n", 1);
    assert(strstr(v, "\033P[FF7B8B]int"));
    assert(strstr(v, "\033P[DDA0FF]f"));
    assert(strstr(v, "\033P[FFB86C]42"));
    assert(strstr(v, "\033P[A6AFBD]// comment"));
    free(v);
    assert(syntax_language("main.c")==1 && syntax_language("test.py")==2 && syntax_language("test.rexx")==3);
    v=syntax_colours("def hello(): # comment\n    return True\n",2);
    assert(v && strstr(v,"\033P[FF7B8B]def") && strstr(v,"\033P[A6AFBD]# comment") && strstr(v,"\033P[FF7B8B]True"));free(v);
    v=syntax_colours("SAY 'hello'\nexit 0\n",3);
    assert(v && strstr(v,"\033P[FF7B8B]SAY") && strstr(v,"\033P[FF7B8B]exit"));free(v);
    assert(syntax_language("src/main.rs")==4);
    v=syntax_colours("fn name() -> &'static str { return \"hello\"; } // note\n",4);
    assert(v && strstr(v,"\033P[FF7B8B]fn") && strstr(v,"\033P[FF7B8B]return") && strstr(v,"\033P[A6AFBD]// note"));free(v);
    s = malloc(32770);
    memset(s, ';', 32768);
    s[32768] = 0;
    roundtrip(s);
    v=syntax_colours(s,1);assert(v && strlen(v)==32768+10);free(v);
    memset(s,'\n',32768);roundtrip(s);
    memset(s,'9',32768);
    for(int i=1;i<32768;i+=2)s[i]=';';
    roundtrip(s);
    s[32768] = 'x';
    s[32769] = 0;
    assert(!syntax_colours(s, 1));
    free(s);
    v = syntax_colours("return text\n\n", 0);
    assert(v && strstr(v, "E6EDF3") && !strstr(v, "FF7B8B"));
    free(v);
    assert(!syntax_colours("\033p[1]text", 1));
    {
        struct ActivityView activity = {0};
        int replace;
        char *chunk;
        chunk = activity_update(&activity, "Hello", "Waiting\n", &replace);
        assert(chunk && replace && strstr(chunk, "P[8BD5FF][Agent]") && strstr(chunk, "P[FFCC80]"));
        assert(strstr(chunk, "\n\033P[FFCC80][Log]") && strstr(chunk, "Waiting")); free(chunk);
        chunk = activity_update(&activity, "Hello", "Waiting\n", &replace);
        assert(chunk && !replace && !*chunk); free(chunk);
        chunk = activity_update(&activity, "Hello world", "Waiting\n", &replace);
        assert(chunk && !replace && strstr(chunk, "[Agent]") && strstr(chunk, " world") && !strstr(chunk, "Hello")); free(chunk);
        chunk = activity_update(&activity, "Hello world!", "Waiting\n", &replace);
        assert(chunk && !replace && strstr(chunk, "!") && !strstr(chunk, "[Agent]")); free(chunk);
        chunk = activity_update(&activity, "Hello world!", "", &replace);
        assert(chunk && replace && strstr(chunk, "Hello world!") && !strstr(chunk, "Waiting")); free(chunk);
        chunk = activity_update(&activity, "Hello world!", "Error\n\033P[000000]bad", &replace);
        assert(chunk && !replace && strstr(chunk, "?P[000000]") && !strstr(chunk, "\033P[000000]")); free(chunk);
        activity_clear(&activity);
        assert(!activity.agent && !activity.log && !activity.bytes);
    }
    return 0;
}
