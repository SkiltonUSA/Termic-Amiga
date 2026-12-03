"""Physical MUI acceptance for queued follow-ups and the recovery window."""
import asyncio
import json
import struct

async def stage(root,out,fixture,shell,push,call):
    base=fixture+'/Projects/fixture'
    rows=[{'id':i+1,'path':base,'profile':'tiny','model':'tiny-2.1','kind':8,
           'readonly':True,'resume':False,'state':0,'text':text}
          for i,text in enumerate(['/remember FIRST_FOLLOWUP','/remember SECOND_FOLLOWUP','/read absent.c'])]
    for name,text in {'Config/last-workspace':base,'Projects/fixture/task.txt':'Original task instructions.\n',
        'Projects/fixture/agent-profile':'tiny','Projects/fixture/command.txt':'Wait 60\n',
        'Config/messages.json':json.dumps({'version':1,'next_id':4,'paused':False,'messages':rows})}.items():
        local=out/name.replace('/','-');local.write_text(text);await push(local,fixture+'/'+name)
    await push(root/'.context/inspect-ui',fixture+'/ClipboardProbe')
    await shell('Protect '+fixture+'/ClipboardProbe +e')

async def exercise(root,out,fixture,shell,push,call,state,click,capture,menu):
    base=fixture+'/Projects/fixture';title='Termic: Follow-up messages';recovery='Termic: Recovery'
    async def key(code,mods=()):
        try:
            for mod in mods:await call('amiga_input_key',{'rawkey':mod,'direction':'down'})
            await call('amiga_input_key',{'rawkey':code,'direction':'down'})
        finally:
            await call('amiga_input_key',{'rawkey':code,'direction':'up'})
            for mod in reversed(mods):await call('amiga_input_key',{'rawkey':mod,'direction':'up'})
        await asyncio.sleep(.3)
    async def paste(text):
        raw=text.encode();chunk=b'CHRS'+struct.pack('>I',len(raw))+raw+b'\0'*(len(raw)%2)
        local=out/'input.iff';local.write_bytes(b'FORM'+struct.pack('>I',len(chunk)+4)+b'FTXT'+chunk)
        await push(local,fixture+'/input.iff');await shell(fixture+'/ClipboardProbe restore-clip '+fixture+'/input.iff')
        await key('34',('67',))
    async def read(path):
        local=out/'read-result'
        for attempt in range(5):
            try:
                await call('amiga_pull_file',{'amiga_path':fixture+'/'+path,'local_path':str(local)})
                return local.read_text()
            except (AssertionError,FileNotFoundError):
                if attempt==4:raise
                await asyncio.sleep(1)
    async def persisted():return json.loads(await read('Config/messages.json'))
    async def wait_states(expected):
        for _ in range(100):
            value=await persisted()
            if [m['state'] for m in value['messages']]==expected:return value
            await asyncio.sleep(1)
        raise AssertionError((expected,value))
    await shell(fixture+'/ClipboardProbe save-clip '+fixture+'/clipboard-backup')
    try:
        await menu('14');p=await state(title,front=True);assert p['address']
        await capture(title,'messages-paused.png')
        await shell('Run >'+base+'/job.log <NIL: '+fixture+'/TermicAgent --shell --project '+base)
        assert 'TermicJob.' in await call('amiga_list_ports',{})
        # Compose while the task instructions are locked by a running worker.
        await state(title,front=True);await click(p['x']+150,p['y']+p['height']-130,title)
        await paste('/read main.c')
        await click(p['x']+120,p['y']+p['height']-65,title)
        queued=await persisted();assert len(queued['messages'])==4,queued
        assert queued['paused'] and queued['messages'][3]['text'].strip()=='/read main.c'
        await click(p['x']+p['width']//2,p['y']+p['height']-65,title)
        queued=await persisted();assert not queued['paused'] and all(m['state']==0 for m in queued['messages']),queued
        await capture(title,'messages-waiting.png')
        final=await wait_states([3,3,2,0]);assert final['paused']
        transcript=await read('Projects/fixture/transcript.txt')
        assert transcript.index('FIRST_FOLLOWUP')<transcript.index('SECOND_FOLLOWUP')
        assert await read('Projects/fixture/task.txt')=='Original task instructions.\n'
        assert (await read('Projects/fixture/agent-profile')).strip()=='tiny'
        await capture(title,'messages-failure.png')
        await click(p['x']+p['width']//2,p['y']+p['height']-65,title)
        assert (await persisted())['paused'],'Resume must require attention entry inspection'
        # Remove only the failed third entry, then explicitly continue the fourth.
        await click(p['x']+130,p['y']+85,title)
        await click(p['x']+250,p['y']+p['height']-34,title)
        rows=(await persisted())['messages'];assert [m['id'] for m in rows]==[1,2,4],rows
        await click(p['x']+p['width']//2,p['y']+p['height']-65,title)
        await wait_states([3,3,3])
        receipt=(await read('Projects/fixture/.message-result')).strip();assert receipt=='4 0',receipt
        before=await read('Projects/fixture/transcript.txt')
        # Re-submitting an already-completed job must not send it twice.
        duplicate=out/'duplicate-job.script'
        duplicate.write_text('FailAt 21\nStack 262144\n'+fixture+'/TermicAgent --message --project '+base+
            ' >'+base+'/duplicate.log\nEcho $RC >'+base+'/duplicate.done\n')
        await push(duplicate,fixture+'/duplicate-job.script')
        await shell('Run >NIL: <NIL: Execute '+fixture+'/duplicate-job.script')
        for _ in range(30):
            if 'FINISHED' in await shell('If EXISTS '+base+'/duplicate.done\n Echo FINISHED\nEndIf'):break
            await asyncio.sleep(1)
        else:raise AssertionError('Duplicate guard worker did not exit')
        assert (await read('Projects/fixture/duplicate.done')).strip()=='20'
        assert await read('Projects/fixture/transcript.txt')==before
        assert (await read('Projects/fixture/.message-result')).strip()=='4 0'
        assert 'already has a receipt' in await read('Projects/fixture/duplicate.log')
        await capture(title,'messages-completed.png')
        await click(p['x']+10,p['y']+8,title)
        # Restart with a completed-but-unacknowledged message and a waiting
        # successor. Startup must reconcile the receipt and remain paused.
        main=await state(front=True)
        await click(main['x']+8,main['y']+main['border']//2)
        for _ in range(45):
            closed=await state()
            if not closed['address'] and not closed['control']:break
            await asyncio.sleep(1)
        else:raise AssertionError('Candidate did not close normally')
        restart=await persisted();restart['messages'][-1]['state']=1
        extra=dict(restart['messages'][-1]);extra.update(id=5,state=0,text='/remember AFTER_RESTART')
        restart['messages'].append(extra);restart.update(next_id=6,paused=False)
        local=out/'restart.json';local.write_text(json.dumps(restart));await push(local,fixture+'/Config/messages.json')
        await shell('Run >NIL: <NIL: '+fixture+'/TermicProfilesTest')
        for _ in range(45):
            if (await state())['address']:break
            await asyncio.sleep(1)
        else:raise AssertionError('Candidate did not reopen')
        await menu('14');p=await state(title,front=True)
        restart=await persisted();assert restart['paused'] and [m['state'] for m in restart['messages']]==[3,3,3,0],restart
        await capture(title,'messages-restarted.png')
        await click(p['x']+p['width']//2,p['y']+p['height']-65,title)
        await wait_states([3,3,3,3])
        await click(p['x']+10,p['y']+8,title)
        await menu('22');r=await state(recovery,front=True);assert r['address']
        await call('amiga_window_resize',{'window':format(r['address'],'08x'),'width':720,'height':420})
        r=await state(recovery)
        await capture(recovery,'recovery.png')
        await click(r['x']+r['width']*2//5,r['y']+r['height']-34,recovery)
        await capture(recovery,'recovery-task-log.png')
        await call('amiga_window_resize',{'window':format(r['address'],'08x'),'width':340,'height':280})
        compact=await state(recovery);assert compact['width']<=340 and compact['height']<=280,compact
        await capture(recovery,'recovery-compact.png')
        await click(compact['x']+10,compact['y']+8,recovery)
        (out/'messages-passed.json').write_text(json.dumps({'startup_paused':True,'compose_while_busy':True,
            'serial_order':True,'failure_pauses':True,'attention_blocks_resume':True,
            'restart_reconciles_receipt_and_pauses':True,'remove_and_resume':True,'duplicate_refused':True,'instructions_preserved':True,'profile_preserved':True,'recovery_and_compact_window':True},indent=2))
    finally:
        await shell(fixture+'/ClipboardProbe restore-clip '+fixture+'/clipboard-backup\nDelete '+fixture+'/clipboard-backup')
