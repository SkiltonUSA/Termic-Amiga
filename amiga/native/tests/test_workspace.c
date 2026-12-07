#include "native.h"
#include "workspace.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
int main(void)
{
    char *text;
    const char *bad[] = {"",         "../main.c",   "src/../main.c", "SYS:main.c",
                         "/main.c",  "src//main.c", ".git/config",   "main.c\n",
                         "main.c\"", "main.c;echo", "main",          "Program",
                         NULL};
    int i;
    assert(source_name("main.c"));
    assert(source_name("src/main.rs"));assert(source_name("Cargo.toml"));assert(source_name("Cargo.lock"));
    assert(!source_name(".cargo/config.toml"));assert(!source_name("other.lock"));
    assert(source_name("src/util.h"));
    assert(source_name("scripts/demo.py"));
    assert(source_name("scripts/demo.rexx"));
    assert(source_name("scripts/demo.rx"));
    for (i = 0; bad[i]; i++)
        assert(!source_name(bad[i]));
    assert(agent_source_name("scripts/demo.py"));assert(agent_source_name("README.md"));
    assert(agent_source_name("docs/notes.txt"));assert(!agent_source_name("state.txt"));
    assert(!agent_source_name("session-123.txt"));assert(!agent_source_name("AGENTS.md"));
    assert(!agent_source_name("build-command.txt"));
    assert(!agent_source_name("State.txt"));assert(!agent_source_name("agents.md"));
    assert(!agent_source_name("src/Session-123.txt"));
    assert(workspace_name_equal("Task/Main.c","task/main.c"));
    assert(save_text("fixture.c", "original", 32));
    assert(save_text("fixture.c", "replacement", 32));
    text = read_text("fixture.c.bak", 32);
    assert(text && !strcmp(text, "original"));
    free(text);
    assert(!save_text("fixture.c", "too large", 2));
    text = read_text("fixture.c", 32);
    assert(text && !strcmp(text, "replacement"));
    free(text);
    assert(save_text("fixture.c", "", 32));
    text = read_text("fixture.c", 32);
    assert(text && !*text);
    free(text);
    assert(!save_text("missing/file.c", "source", 32));
    puts("Workspace paths, backup saves, empty files and failure preservation passed.");
    return 0;
}
