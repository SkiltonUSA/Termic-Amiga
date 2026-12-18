#include <assert.h>
#include "../note_preview.h"

int main(void)
{
    char input[]="# Plan\r\n- [x] Done\n- [ ] Test\n> Quote\n```c\n#define VALUE 1\n```\n";
    char *view=note_preview(input), *large;
    int i;
    assert(view && !strcmp(view,"\033P[79C8FF]Plan\n\033P[8FE3A4][x] Done\n"
        "\033P[F2B66D][ ] Test\n\033P[FFB86C]> Quote\n\033P[8FE3A4]#define VALUE 1\n"));
    assert(input[0]=='#');free(view);
    view=note_preview("x\033P[000000]y\n#literal\n####### seven\n<code>");
    assert(view && !strcmp(view,"x P[000000]y\n#literal\n####### seven\n<code>"));free(view);
    view=note_preview("");assert(view && !*view);free(view);
    large=malloc(32770);assert(large);
    for(i=0;i<32768;i+=4)memcpy(large+i,"# x\n",4);
    large[32768]=0;
    view=note_preview(large);
    assert(view && strlen(view)<=32768+16384 && !strcmp(view+strlen(view)-2,"x\n"));
    free(view);large[32768]='x';large[32769]=0;
    assert(!note_preview(large));free(large);return 0;
}
