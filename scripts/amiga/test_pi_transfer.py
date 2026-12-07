"""Bidirectional source snapshots with real Git and native fault recovery."""
from pathlib import Path
import subprocess
import tempfile
import unittest
import json
from unittest.mock import patch
import test_pi_git as fixture
pi = fixture.pi


class PiTransferGit(fixture.PiGitTests):
    def test_export_exact_bytes_skips_unsupported_and_stays_read_only(self):
        self.prepare()
        (self.repo/'source.py').write_bytes(b'# caf\xe9\n')
        (self.repo/'binary.c').write_bytes(b'a\0b')
        (self.repo/'Tasks').mkdir();(self.repo/'Tasks/task.c').write_text('private')
        (self.repo/'link.c').symlink_to('main.c')
        self.git('add', '.');self.git('commit', '-m', 'Export fixture')
        original=self.git('rev-parse', 'HEAD')
        result=self.action('pull')
        self.assertEqual(result['transfer'], {'main.c': b'original\n'.hex(), 'source.py': b'# caf\xe9\n'.hex()})
        self.assertIn('Skipped 3',result['text'])
        self.assertEqual(self.git('rev-parse', 'HEAD'),original)
        self.assertFalse(list(self.workspace.glob('git-sync-*.json')))

    def test_acknowledged_baseline_conflicts_and_deletions(self):
        self.prepare();self.options['title']='Native sync'
        initial=self.action('pull')['transfer']
        options=dict(self.options,action='sync')
        result=self.worker.git(self.workspace,options,{'main.c':'amiga\n','other.py':'new\n'},initial)
        self.assertEqual(result['baseline']['main.c'],b'amiga\n'.hex())
        base=result['baseline']
        # No acknowledgement of later Pi commits: preserve both sides.
        (self.repo/'main.c').write_text('Pi edit\n');self.git('add','.');self.git('commit','-m','Pi edit')
        with self.assertRaisesRegex(ValueError,'changed since last sync'):
            self.worker.git(self.workspace,options,{'other.py':'must not change\n'},base)
        self.assertEqual((self.repo/'other.py').read_text(),'new\n')
        base=self.action('pull')['transfer']
        result=self.worker.git(self.workspace,options,{'other.py':'new\n'},base)
        self.assertFalse((self.repo/'main.c').exists())
        self.assertEqual(result['baseline'],{'other.py':b'new\n'.hex()})
        self.assertEqual(self.git('status','--porcelain'),'')

    def test_snapshot_limits_and_case_collisions(self):
        self.prepare();(self.repo/'MAIN.c').write_text('collision')
        self.git('add','.');self.git('commit','-m','Case collision')
        # Case-insensitive Mac filesystems cannot represent this fixture.
        if len(list(self.repo.glob('*.[cC]')))>1:
            with self.assertRaisesRegex(ValueError,'Case-colliding'):self.action('pull')
        for snapshot in ({'../x.c':'01'},{'Tasks/x.c':'01'},{'main.c':'00'},{'main.c':'xz'},
                         {'main.c':'a'},{'main.c':'01'*32769},{'AGENTS.md':'01'}):
            with self.subTest(snapshot=list(snapshot)),self.assertRaises(ValueError):pi.decode_snapshot(snapshot)

    def test_queue_transfer_receipt_and_heartbeat_capability(self):
        self.prepare()
        value=fixture.job('git',dict(self.options,action='pull'))
        pi.atomic(self.worker.jobs/(value['id']+'.req'),value)
        self.assertTrue(self.worker.tick())
        result=json.loads((self.worker.jobs/(value['id']+'.res')).read_text())
        self.assertEqual(result['transfer'],{'main.c':b'original\n'.hex()})
        self.assertEqual(json.loads((self.worker.jobs/'ready.json').read_text())['git_transfer'],1)

    def test_upstream_is_explicit_and_never_replaces_origin(self):
        self.prepare();self.options['upstream']='other/source'
        with self.assertRaises(RuntimeError):self.action('fetch')
        self.action('set-upstream')
        self.assertEqual(self.git('remote','get-url','origin').strip(),'https://github.com/example/fixture.git')
        self.assertEqual(self.git('remote','get-url','upstream').strip(),'https://github.com/other/source.git')
        command=self.worker.command
        def offline(args,**kwargs):
            if args[-3:]==['fetch','--no-tags','upstream']:return 'fixture fetch'
            return command(args,**kwargs)
        with patch.object(self.worker,'command',side_effect=offline):
            self.assertIn('Fetched upstream',self.action('fetch'))
        self.options['upstream']='different/source'
        with self.assertRaisesRegex(ValueError,'Configure'):self.action('fetch')

    def test_merge_pr_pins_reviewed_head_and_refuses_ambiguous_or_fork_pr(self):
        self.prepare();head=self.git('rev-parse','HEAD').strip();command=self.worker.command
        rows=[{'number':42,'headRefOid':head,'isCrossRepository':False}]
        calls=[]
        def cli(args,**kwargs):
            if args[:3]==['gh','pr','list']:return json.dumps(rows)
            if args[:3]==['gh','pr','merge']:calls.append(args);return 'Merged\n'
            return command(args,**kwargs)
        with patch.object(self.worker,'github_check'),patch.object(self.worker,'command',side_effect=cli):
            self.action('merge-pr')
            self.assertEqual(calls[0][-2:],['--match-head-commit',head])
            for invalid in ([],rows+rows,[dict(rows[0],headRefOid='0'*40)],[dict(rows[0],isCrossRepository=True)]):
                rows=invalid
                with self.assertRaises(ValueError):self.action('merge-pr')
        self.assertEqual(len(calls),1)


class NativeImport(unittest.TestCase):
    def test_conflicts_deletions_encoding_and_interrupted_recovery(self):
        root=Path(__file__).resolve().parents[2]/'amiga/native'
        with tempfile.TemporaryDirectory() as directory:
            source=Path(directory)/'check.c';binary=Path(directory)/'check'
            source.write_text(r'''
#include <assert.h>
#include "native.h"
#include "workspace.h"
static int fault_count=-1;
static int fault_save(const char *path,const char *text,unsigned long limit) {
 if(!strcmp(path,"nested/a.c") && fault_count==0)return 0;
 if(!strcmp(path,"main.c") && fault_count>0)fault_count--;
 return save_text(path,text,limit);
}
#define save_text fault_save
#include "pi_transfer.h"
#undef save_text
static cJSON *map(const char *raw){cJSON *j=cJSON_Parse(raw);assert(j);return j;}
static void expect(const char *name,const char *bytes){char *s=read_text(name,32768);assert(s && !strcmp(s,bytes));free(s);}
int main(void) {
 cJSON *j,*baseline;char *s;
 assert(!pit_name("Tasks/x.c") && !pit_name("Program/x.c") && !pit_name("AGENTS.md"));
 assert(!pit_name("../x.c") && !pit_name("abcdefghijabcdefghijabcdefg.c"));
 j=map("{\"main.c\":\"636166e90a\",\"nested/a.c\":\"6f6c640a\"}");
 assert(pit_import(j,"example/fixture","termic/test"));cJSON_Delete(j);
 expect("main.c","caf\xe9\n");expect("nested/a.c","old\n");
 assert(save_text("main.c","local\n",32768));
 j=map("{\"main.c\":\"636166e90a\",\"nested/a.c\":\"6e65770a\"}");
 assert(pit_import(j,"example/fixture","termic/test"));expect("main.c","local\n");expect("nested/a.c","new\n");cJSON_Delete(j);
 j=map("{\"main.c\":\"72656d6f74650a\",\"nested/a.c\":\"6d757374206e6f74207772697465\"}");
 assert(!pit_import(j,"example/fixture","termic/test"));expect("nested/a.c","new\n");cJSON_Delete(j);
 assert(save_text("main.c","caf\xe9\n",32768));
 j=map("{\"main.c\":\"6e65770a\",\"nested/a.c\":\"616761696e0a\"}");
 fault_count=1;assert(!pit_import(j,"example/fixture","termic/test"));expect("main.c","new\n");expect("nested/a.c","new\n");
 assert(pit_exists(".pi-import.json")==1);
 assert(save_text("nested/a.c","edit during failure",32768));fault_count=-1;
 assert(!pit_recover());expect("nested/a.c","edit during failure");
 assert(save_text("nested/a.c","new\n",32768));assert(pit_recover());expect("nested/a.c","again\n");cJSON_Delete(j);
 j=map("{\"main.c\":\"6e65770a\"}");assert(pit_import(j,"example/fixture","termic/second"));cJSON_Delete(j);
 assert(pit_exists("nested/a.c")==0);expect("nested/a.c.bak","again\n");
 baseline=pit_baseline("example/fixture","termic/second",0);assert(baseline);cJSON_Delete(baseline);
 assert(!pit_baseline("example/fixture","termic/test",0));
 assert(!pit_baseline("other/repo","termic/second",1));
 assert(symlink("main.c","link.c")==0);
 j=map("{\"main.c\":\"6e65770a\",\"link.c\":\"756e73616665\"}");assert(!pit_import(j,"example/fixture","termic/second"));cJSON_Delete(j);
 expect("main.c","new\n");return 0;
}
'''.replace('#include <assert.h>','#include <assert.h>\n#include <string.h>'))
            subprocess.run(['cc','-std=c99','-D_DARWIN_C_SOURCE','-fsanitize=address,undefined','-I'+str(root),str(source),str(root/'vendor/cJSON.c'),str(root/'workspace.c'),str(root/'files.c'),'-o',str(binary)],check=True)
            subprocess.run([str(binary)],cwd=directory,check=True)
