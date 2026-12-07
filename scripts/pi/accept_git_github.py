#!/usr/bin/env python3
"""Explicit GitHub acceptance on temporary branches of Termic-Amiga only.

Runs on the Pi as its ordinary user. Never merges into main. It creates one
clearly labelled test PR into a temporary base, verifies its merge, then removes
only the two branches it created. The merged test PR remains as audit evidence.
"""
import argparse
import json
import os
from pathlib import Path
import time
import uuid
from worker import Worker, atomic


def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--receipt',required=True,type=Path)
    parser.add_argument('--confirm-test-pr',action='store_true',required=True)
    args=parser.parse_args()
    # Match the installed service PATH when launched through the Pi console.
    os.environ["PATH"]=str(Path.home()/".local/bin")+os.pathsep+os.environ.get("PATH","/usr/bin:/bin")
    suffix=time.strftime('%Y%m%d-%H%M%S')+'-'+uuid.uuid4().hex[:6]
    owner='SkiltonUSA/Termic-Amiga'
    base='termic/accept-base-'+suffix
    branch='termic/accept-task-'+suffix
    state=Path.home()/'.local/state/termic-pi/acceptance'/suffix
    # Use a private non-service queue; this harness invokes Git directly.
    worker=Worker(state/'transport',state/'worker')
    root=worker.workspace('Termic GitHub acceptance '+suffix)
    options={'action':'status','repository':owner,'branch':branch,'base':'main',
             'title':'Termic Pi Git acceptance '+suffix,
             'body':'Automated Termic Amiga acceptance. This PR targets a temporary test base, never main. Tests Pi-hosted sync, push, PR creation and commit-pinned merge.'}
    report={'status':'failed','repository':owner,'base':base,'branch':branch,'main_modified':False}
    def git(*parts):
        return worker.command(['git','-c','core.hooksPath=/dev/null','-C',str(root/'git'),*parts])
    try:
        worker.github_check(owner)
        worker.git(root,options,{})
        git('config','user.name','Termic acceptance')
        git('config','user.email','acceptance@example.invalid')
        original=git('rev-parse','HEAD').strip()
        report['base_commit']=original
        # No force. Unique names and no pre-existing refs are a prerequisite.
        if git('ls-remote','--heads','origin','refs/heads/'+base,'refs/heads/'+branch).strip():
            raise ValueError('Acceptance branch already exists; preserved')
        git('push','origin',original+':refs/heads/'+base)
        options['base']=base
        name='accept-'+suffix[-6:]+'.c'
        result=worker.git(root,dict(options,action='pr'),{name:'/* Termic Pi Git acceptance: '+suffix+' */\n'}, {})
        report['pr_result']=result['text']
        report['head']=git('rev-parse','HEAD').strip()
        worker.git(root,dict(options,action='push'),{})
        rows=json.loads(worker.command(['gh','pr','list','--repo',owner,'--head',branch,'--base',base,
                                       '--state','open','--json','number,url,headRefOid']))
        if len(rows)!=1 or rows[0]['headRefOid']!=report['head']:raise ValueError('Unexpected test PR')
        report['pr_url']=rows[0]['url'];report['pr_number']=rows[0]['number']
        report['merge_result']=worker.git(root,dict(options,action='merge-pr'),{})
        view=json.loads(worker.command(['gh','pr','view',str(rows[0]['number']),'--repo',owner,
                                        '--json','state,baseRefName,headRefName,mergeCommit']))
        if view['state']!='MERGED' or view['baseRefName']!=base or view['headRefName']!=branch:
            raise ValueError('Test PR merge not verified')
        report['merge_commit']=view['mergeCommit']['oid']
        remote=git('ls-remote','--heads','origin','refs/heads/'+base).split()[0]
        if remote!=report['merge_commit']:raise ValueError('Temporary base does not match merged commit')
        # Delete only refs whose exact tips still match the commits we verified.
        git('push','--force-with-lease=refs/heads/'+branch+':'+report['head'],
            '--force-with-lease=refs/heads/'+base+':'+remote,'origin',':refs/heads/'+branch,':refs/heads/'+base)
        report.update(status='completed',temporary_branches_removed=True,private_fixture=str(root))
    except Exception as error:
        report['error']=type(error).__name__+': '+str(error)
        # Preserve refs and checkout after any uncertainty; operator can inspect.
    atomic(args.receipt,report)
    print(json.dumps(report),flush=True)
    return 0 if report['status']=='completed' else 20


if __name__=='__main__':
    raise SystemExit(main())
