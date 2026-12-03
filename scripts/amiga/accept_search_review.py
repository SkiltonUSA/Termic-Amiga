"""Written UI acceptance using synthetic files; invoked by accept_agents."""
import asyncio
import json
import struct

BEFORE='/* original review fixture */\n#include <stdio.h>\nint main(void) { return 0; }\n'
AFTER='/* generated review fixture */\n#include <stdio.h>\nint main(void) { return 42; }\n'

async def stage(root,out,fixture,shell,push,call):
    base=fixture+'/Projects/fixture'
    await shell('MakeDir '+base+'/src')
    files={'Config/last-workspace':base,'Projects/fixture/main.c':AFTER,
           'Projects/fixture/task.txt':'Synthetic review task.\n',
           'Projects/fixture/src/search.c':'/* WORKSPACE_SEARCH_TOKEN */\nint helper(void) { return 7; }\n',
           'Projects/fixture/.review-00.before':BEFORE,'Projects/fixture/.review-00.after':AFTER,
           'Projects/fixture/.review.json':json.dumps({'files':[{'name':'main.c','slot':0,'existed':True}]})}
    for name,text in files.items():
        local=out/name.replace('/','-');local.write_text(text);await push(local,fixture+'/'+name)
    await push(root/'.context/inspect-ui',fixture+'/ClipboardProbe')
    await shell('Protect '+fixture+'/ClipboardProbe +e')

async def exercise(root,out,fixture,shell,push,call,state,click,capture,menu):
    base=fixture+'/Projects/fixture';search='Termic: Find in workspace';review='Termic: Review agent changes'
    async def key(code,mods=()):
        try:
            for mod in mods:await call('amiga_input_key',{'rawkey':mod,'direction':'down'})
            await call('amiga_input_key',{'rawkey':code,'direction':'down'})
        finally:
            await call('amiga_input_key',{'rawkey':code,'direction':'up'})
            for mod in reversed(mods):await call('amiga_input_key',{'rawkey':mod,'direction':'up'})
        await asyncio.sleep(.3)
    async def paste(text):
        raw=text.encode('ascii');chunk=b'CHRS'+struct.pack('>I',len(raw))+raw+b'\0'*(len(raw)%2)
        local=out/'search-input.iff';local.write_bytes(b'FORM'+struct.pack('>I',len(chunk)+4)+b'FTXT'+chunk)
        await push(local,fixture+'/input.iff');await shell(fixture+'/ClipboardProbe restore-clip '+fixture+'/input.iff')
        await key('34',('67',))
    async def read(name):
        local=out/'read-result';await call('amiga_pull_file',{'amiga_path':base+'/'+name,'local_path':str(local)})
        return local.read_text()
    await shell(fixture+'/ClipboardProbe save-clip '+fixture+'/clipboard-backup')
    try:
        await menu('23');await asyncio.sleep(1);p=await state(search,front=True);assert p['address']
        await paste('WORKSPACE_SEARCH_TOKEN');await key('44');await asyncio.sleep(2)
        await capture(search,'workspace-search.png')
        (out/'search-geometry.json').write_text(json.dumps(p))
        await click(p['x']+120,p['y']+102,search)
        await click(p['x']+120,p['y']+p['height']-34,search)
        await key('20',('67',));await key('33',('67',))
        await shell(fixture+'/ClipboardProbe save-clip '+fixture+'/opened.iff')
        clip=out/'opened.iff';await call('amiga_pull_file',{'amiga_path':fixture+'/opened.iff','local_path':str(clip)})
        assert b'WORKSPACE_SEARCH_TOKEN' in clip.read_bytes(), 'Search result did not open source'
        await state(search,front=True);await click(p['x']+10,p['y']+8,search)
        await menu('16');p=await state(review,front=True);assert p['address']
        await capture(review,'individual-review.png')
        (out/'review-geometry.json').write_text(json.dumps(p))
        await click(p['x']+120,p['y']+242,review)
        await click(p['x']+120,p['y']+p['height']-64,review)
        await paste('Keep this comment; restore the return value.')
        await click(p['x']+650,p['y']+p['height']-64,review)
        task=await read('task.txt')
        assert 'Review main.c, generated line 1:' in task and 'Keep this comment' in task,task
        await click(p['x']+225,p['y']+p['height']-94,review)
        journal=json.loads(await read('.review.json'));assert len(journal['files'])==1
        slot=journal['files'][0]['slot']
        assert await read(f'.review-{slot:02d}.before')==BEFORE.replace('original','generated')
        assert await read('main.c')==AFTER
        await click(p['x']+120,p['y']+242,review)
        await capture(review,'selected-change.png')
        await click(p['x']+650,p['y']+p['height']-94,review)
        confirm=await state('Revert agent edit',front=True);assert confirm['address']
        await click(confirm['x']+confirm['width']//4,confirm['y']+confirm['height']-20,'Revert agent edit')
        assert await read('main.c')==BEFORE.replace('original','generated')
        assert not json.loads(await read('.review.json'))['files']
        await capture(review,'review-resolved.png')
        # Resize each auxiliary window to the minimum target geometry.
        await call('amiga_window_resize',{'window':format(p['address'],'08x'),'width':340,'height':280})
        compact=await state(review);assert compact['width']<=340 and compact['height']<=280,compact
        await capture(review,'review-compact.png')
        await click(compact['x']+10,compact['y']+8,review)
        (out/'search-review-passed.json').write_text(json.dumps({'nested_search_open':True,
            'comment_appended_without_launch':True,'accept_one_change':True,'revert_other_change':True,
            'compact_review':True},indent=2))
    finally:
        await shell(fixture+'/ClipboardProbe restore-clip '+fixture+'/clipboard-backup\nDelete '+fixture+'/clipboard-backup')
