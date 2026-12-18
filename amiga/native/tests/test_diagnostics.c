#include "diagnostics.h"
#include <assert.h>
#include <string.h>
#include <stdio.h>
int main(void)
{
    struct Diagnostic rows[4];
    const char *log="warning 12 in line 4 of \"main.c\": fixture\n"
        "src/util.h:8:3: error: fixture\n../../secret.c:2:bad\n"
        "main.c:0:error\nmain.c:abc:error\nProgram ran\n";
    assert(diagnostics_parse("[Group] main.c:1: same file\n[Group] error in line 4 of \"main.c\"\n",rows,4)==0);
    assert(diagnostics_parse(log,rows,4)==2);
    assert(rows[0].line==4 && !strcmp(rows[0].path,"main.c"));
    assert(rows[0].column==0 && rows[1].column==2);
    assert(rows[1].line==8 && !strcmp(rows[1].path,"src/util.h"));
    assert(diagnostics_parse(log,rows,1)==1);
    assert(diagnostics_parse("error in line 4 of \"main.c\"\n",rows,4)==1);
    assert(diagnostics_parse("ignored in line 4\n\"main.c\"",rows,4)==0);
    {
        struct DiagnosticCursor cursor={0};
        const char *start="main.c:8: error\nprogress\n";
        char buffer[256];
        strcpy(buffer,start);
        strcat(buffer,"src/util.h:2");
        assert(diagnostics_update(buffer,rows,4,&cursor)==1);
        assert(cursor.complete==1 && cursor.offset==strlen(start));
        strcat(buffer,": warning");
        assert(diagnostics_update(buffer,rows,4,&cursor)==2);
        assert(cursor.complete==1 && !strcmp(rows[1].message,"src/util.h:2: warning"));
        strcat(buffer," continued\nwarning in line 13 of \"sub.c\"\n");
        assert(diagnostics_update(buffer,rows,4,&cursor)==3);
        assert(cursor.complete==3 && cursor.offset==strlen(buffer));
        assert(!strcmp(rows[1].message,"src/util.h:2: warning continued"));
        assert(rows[2].line==13 && !strcmp(rows[2].path,"sub.c"));
        strcat(buffer,"more output\n");
        assert(diagnostics_update(buffer,rows,4,&cursor)==3 && cursor.offset==strlen(buffer));
    }
    puts("VBCC and GCC diagnostic locations and invalid paths passed.");return 0;
}
