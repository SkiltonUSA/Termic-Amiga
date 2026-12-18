from pathlib import Path
import subprocess
import tempfile
import unittest

class PiProtocol(unittest.TestCase):
    def test_native_receipt_validation_and_console_encoding(self):
        root=Path(__file__).resolve().parents[2]/'amiga/native'
        with tempfile.TemporaryDirectory() as directory:
            source=Path(directory)/'check.c';binary=Path(directory)/'check'
            source.write_text(r'''
#include "pi_reply.h"
#include "pi_git_config.h"
#include <assert.h>
int main(void) {
 cJSON *r;char *text;
 assert(!strcmp(pi_git_action("--status"),"status"));
 assert(!strcmp(pi_git_action("--init"),"status"));
 assert(!strcmp(pi_git_action("--branches"),"branches"));
 assert(!strcmp(pi_git_action("--branch"),"create"));
 assert(!strcmp(pi_git_action("--checkout"),"checkout"));
 assert(!strcmp(pi_git_action("--diff"),"diff"));
 assert(!strcmp(pi_git_action("--commit"),"sync"));
 assert(!pi_git_action("--shell"));
 assert(pi_git_snapshot("sync") && pi_git_snapshot("pr") && pi_git_snapshot("prepare"));
 assert(pi_git_review("stage-hunk") && pi_git_review("pull-review") && !pi_git_review("sync"));
 assert(!pi_git_snapshot("create") && !pi_git_snapshot("merge-base"));
 r=cJSON_Parse("{\"protocol\":1,\"id\":\"fixture\",\"status\":\"completed\",\"text\":\"caf\\u00e9 \\u03a9\\ud83d\\ude00\"}");
 assert(pi_reply(r,"wrong",&text)==-1);
 assert(pi_reply(r,"fixture",&text)==0);
 assert(!strcmp(text,"caf\xe9 ??"));cJSON_Delete(r);
 r=cJSON_Parse("{\"protocol\":2,\"id\":\"fixture\",\"status\":\"completed\",\"text\":\"test\"}");
 assert(pi_reply(r,"fixture",&text)==-1);cJSON_Delete(r);
 r=cJSON_Parse("{\"protocol\":1,\"id\":\"fixture\",\"status\":\"completed\"}");
 assert(pi_reply(r,"fixture",&text)==-1);cJSON_Delete(r);
 r=cJSON_Parse("{\"protocol\":1,\"id\":\"fixture\",\"status\":\"cancelled\",\"text\":\"stopped\"}");
 assert(pi_reply(r,"fixture",&text)==20);cJSON_Delete(r);
 assert(pi_reply(NULL,"fixture",&text)==-1);return 0;
}
''')
            subprocess.run(['cc','-std=c99','-fsanitize=address,undefined','-I'+str(root),str(source),str(root/'vendor/cJSON.c'),'-o',str(binary)],check=True)
            subprocess.run([str(binary)],check=True)
