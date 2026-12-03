#define TERMIC_LAYOUT_TEST
#include "../install_layout.h"
#include <assert.h>
int main(void)
{
    assert(!strcmp(termic_layout_project("Work:Termic-Amiga/Program",0),"Termic:/Projects"));
    assert(!strcmp(termic_layout_project("Work:Termic-Amiga/pRoGrAm",1),"Termic:/Projects/Starter"));
    assert(!strcmp(termic_layout_project("Work:Termic-Amiga",0),"Termic:Projects"));
    assert(!strcmp(termic_layout_project("Work:Acceptance/test",1),"Termic:Project"));
    assert(!strcmp(termic_layout_project("Work:Program-old",0),"Termic:Projects"));
    assert(!strcmp(termic_layout_project("Work:Pro",0),"Termic:Projects"));
    assert(!strcmp(termic_layout_project("",1),"Termic:Project"));
    return 0;
}
