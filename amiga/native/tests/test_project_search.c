#define _DEFAULT_SOURCE
#include "project_search.h"
#include "workspace.h"
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <sys/stat.h>
#include <unistd.h>
static void finish(struct ProjectSearch *s)
{
    unsigned turns=0;while(project_search_step(s))assert(++turns<4200);
    assert(!s->frames && !s->depth);
}
int main(void)
{
    struct ProjectSearch s={0};unsigned i;FILE *f;
    assert(!mkdir("project",0700));assert(!mkdir("project/src",0700));
    assert(!mkdir("project/Tasks",0700));assert(!mkdir("outside",0700));
    assert(save_text("project/src/main.c","Hello world\nHELLO again\n",32768));
    assert(save_text("project/Tasks/hidden.c","Hello",32768));
    assert(save_text("project/job.log","Hello",32768));
    assert(save_text("project/session.txt","Hello",32768));
    assert(save_text("outside/escape.c","Hello",32768));
    assert(!symlink("../outside","project/link"));
    assert(!symlink("../outside/escape.c","project/alias.c"));
    f=fopen("project/binary.c","wb");assert(f);fwrite("Hello\0world",1,11,f);fclose(f);
    f=fopen("project/large.c","wb");assert(f);for(i=0;i<33000;i++)fputc('x',f);fclose(f);
    assert(project_search_start(&s,"project","hello",0));finish(&s);
    assert(s.count==2 && s.files==1 && s.skipped==2);
    assert(!strcmp(s.hits[0].path,"src/main.c") && s.hits[1].line==2 && s.hits[1].column==0);
    assert(project_search_start(&s,"project","Hello",1));finish(&s);assert(s.count==1);
    assert(project_search_start(&s,"project","much longer than any input line",0));finish(&s);assert(s.count==0);
    assert(project_search_start(&s,"project","world",0));finish(&s);assert(s.count==1 && s.hits[0].column==6);
    assert(project_search_start(&s,"project","hello",0));assert(project_search_step(&s));
    project_search_close(&s);assert(!s.running && !s.frames);
    f=fopen("project/many.c","wb");assert(f);for(i=0;i<200;i++)fputs("hello\n",f);fclose(f);
    assert(project_search_start(&s,"project","hello",0));finish(&s);assert(s.count==SEARCH_MAX && s.limited);
    assert(!project_search_start(&s,"absent","hello",0) && s.failed);
    assert(!project_search_start(&s,"project","",0));
    puts("Incremental search: nested files, case, locations, exclusions, symlinks, binary/size limits and cancellation PASS");
    return 0;
}
