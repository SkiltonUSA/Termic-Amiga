#include "native.h"
#include "conversation.h"
#include "panel_prefs.h"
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
    struct PanelPrefs prefs=PANEL_DEFAULTS;
    char chatpath[128];
    assert(panel_parse(&prefs,"1 0 1 1 1 28 58 22 50 50"));
    panel_format(chatpath,&prefs);assert(!strcmp(chatpath,"1 0 1 1 1 28 58 22 50 50"));
    assert(!panel_parse(&prefs,"1 0 1 1 0 0 1 2 3 4"));
    assert(!panel_parse(&prefs,"1 0 1 1 0 1 2 3 4 5 bad"));
    assert(!panel_parse(&prefs,"10 1 1 1 24 70 22 80 120"));
    assert(prefs.nav==28 && prefs.upper==50);
    assert(chat_read("")==1);
    assert(save_text(".conversation","3",1) && chat_read("")==3);
    assert(chat_file(chatpath,sizeof(chatpath),"Work:App",3,"transcript.txt"));
    assert(!strcmp(chatpath,"Work:App/.chat3/transcript.txt"));
    assert(!agent_source_name(".chat3/transcript.txt"));
    assert(!chat_file(chatpath,sizeof(chatpath),"",5,"session.txt"));
    assert(!chat_file(chatpath,3,"",2,"session.txt"));
    assert(save_text(".conversation","22",2) && !chat_read(""));
    assert(save_text(".conversation","0",1) && !chat_read(""));
    assert(!strcmp(chat_transcript(1),"transcript.txt"));
    assert(source_name("main.c"));
    assert(source_name("docs/a.HTML") && source_name("index.htm") && source_name("button.svg"));
    assert(!agent_source_name("docs/a.HTML") && !agent_source_name("index.htm") && !agent_source_name("button.svg"));
    assert(!source_name("../index.html") && !source_name(".private.svg"));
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
    assert(!agent_source_name("s5-0123456789abcdef.txt"));
    assert(!agent_source_name("lib/S6-0123456789abcdef.txt"));
    assert(agent_source_name("s5-notes.txt"));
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
