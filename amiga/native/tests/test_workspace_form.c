#include "../workspace_form.h"
#include <assert.h>
#include <stdio.h>
int main(void)
{
 char repo[202],slug[32];
 assert(workspace_repository(" https://github.com/acme/hello-amiga.git/ ",repo,sizeof(repo)) && !strcmp(repo,"acme/hello-amiga"));
 assert(workspace_repository("acme/hello-amiga",repo,sizeof(repo)) && !strcmp(repo,"acme/hello-amiga"));
 assert(workspace_repository("",repo,sizeof(repo)) && !*repo);
 assert(!workspace_repository("https://alice:secret@github.com/acme/repo",repo,sizeof(repo)));
 assert(!workspace_repository("https://github.com/acme/repo/tree/main",repo,sizeof(repo)));
 assert(!workspace_repository("acme/repo?token=secret",repo,sizeof(repo)));
 assert(!workspace_repository("../repo",repo,sizeof(repo)));
 assert(!workspace_repository("acme/..",repo,sizeof(repo)));
 assert(!workspace_repository("acme/repo\nRun",repo,sizeof(repo)));
 assert(!workspace_repository("git@github.com:acme/repo",repo,sizeof(repo)));
 assert(!workspace_repository("acme/repo",repo,5));
 assert(workspace_title_valid("Hello Amiga"));assert(!workspace_title_valid("   "));
 assert(!workspace_title_valid("Hello\33bAmiga"));assert(!workspace_title_valid("Bad\nName"));
 workspace_slug("Hello Amiga!",slug);assert(!strcmp(slug,"hello-amiga"));
 workspace_slug("../Tasks",slug);assert(!strcmp(slug,"workspace-tasks"));
 workspace_slug("A very long title exceeding the drawer limit",slug);assert(strlen(slug)<=22);
 workspace_slug("!!!",slug);assert(!strcmp(slug,"workspace"));
 puts("Workspace repository validation and safe title-derived drawers passed.");return 0;
}
