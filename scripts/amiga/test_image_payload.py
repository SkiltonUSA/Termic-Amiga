import asyncio
import json
from pathlib import Path
import struct
import subprocess
import tempfile
from types import SimpleNamespace
import unittest
from unittest.mock import AsyncMock
import zlib
from image_payload import image_info,validate_images,fetch_images,claude_input,codex_images_supported,MAX_IMAGE
from test_codex_relay import job


def png():
    def chunk(kind,data):return struct.pack('>I',len(data))+kind+data+struct.pack('>I',zlib.crc32(kind+data))
    return b'\x89PNG\r\n\x1a\n'+chunk(b'IHDR',struct.pack('>IIBBBBB',2,2,8,2,0,0,0))+chunk(b'IDAT',zlib.compress(b'\0\xff\0\0\0\xff\0'*2))+chunk(b'IEND',b'')


def image_job():
    data=job();raw=png()
    data.update(protocol=3,workspace='DH0:Fixture/Task',profile='codex',images=[
        {'name':'image-0001.png','type':'image/png','size':len(raw),'crc32':f'{zlib.crc32(raw):08x}'}])
    return data


class ImagePayload(unittest.IsolatedAsyncioTestCase):
    async def test_header_and_metadata_limits(self):
        self.assertEqual(image_info(png()),('image/png',2,2))
        for data in (b'not an image',png()[:20],png()+b'x'*MAX_IMAGE,png()[:16]+b'\xff'*8+png()[24:]):
            with self.assertRaises(ValueError):image_info(data)
        value=image_job();validate_images(value)
        for changed in ({'name':'../other.png'},{'size':True},{'type':'image/jpeg'},{'crc32':'xyz'}):
            value=image_job();value['images'][0].update(changed)
            with self.assertRaises(ValueError):validate_images(value)
        for provider in ('cursor','git'):
            value=image_job();value['provider']=provider
            with self.assertRaises(ValueError):validate_images(value)
        value=image_job();value['images']*=2
        with self.assertRaises(ValueError):validate_images(value)

    async def test_transfer_matches_bytes_and_never_accepts_changed_file(self):
        value=image_job()
        async def call(name,args,**kwargs):
            self.assertEqual(name,'amiga_pull_file')
            self.assertEqual(args['amiga_path'],'DH0:Fixture/Task/.attachments/image-0001.png')
            Path(args['local_path']).write_bytes(png())
            return SimpleNamespace(isError=False,content=[SimpleNamespace(text='OK')])
        bridge=SimpleNamespace(session=SimpleNamespace(call_tool=AsyncMock(side_effect=call)))
        with tempfile.TemporaryDirectory() as directory:
            images=await fetch_images(bridge,value,directory)
            payload=claude_input('Describe selected image',images)
            self.assertEqual(payload['message']['content'][0]['source']['media_type'],'image/png')
            self.assertNotIn(directory,json.dumps(payload))
            value['images'][0]['crc32']='00000000'
            with self.assertRaisesRegex(ValueError,'checksum'):await fetch_images(bridge,value,directory)
            for root in ('DH0:Fixture/../Config','/tmp/outside','DH0:Fixture/other:device','DH0:Fixture//bad'):
                value=image_job();value['workspace']=root
                with self.assertRaises(ValueError):await fetch_images(bridge,value,directory)

    async def test_model_requires_advertised_image_capability(self):
        server=SimpleNamespace(rpc=AsyncMock(side_effect=[{'data':[],'nextCursor':'next'},
            {'data':[{'id':'example','model':'example','inputModalities':['text','image']}]}]))
        await codex_images_supported(server,'example')
        server.rpc=AsyncMock(return_value={'data':[{'id':'example','inputModalities':['text']}]})
        with self.assertRaisesRegex(ValueError,'does not advertise'):await codex_images_supported(server,'example')

    async def test_native_bytes_dimensions_manifest_and_old_task_compatibility(self):
        root=Path(__file__).resolve().parents[2]/'amiga/native'
        with tempfile.TemporaryDirectory() as directory:
            where=Path(directory);(where/'input.png').write_bytes(png())
            source=where/'image.c';binary=where/'image'
            source.write_text(r'''
#include "agent_images.h"
#include <assert.h>
int main(void) {
 struct AgentImage info;unsigned char *bytes;char *raw;cJSON *list,*request;
 assert(attachment_name("image-0001.png") && !attachment_name("../outside.png"));
 list=attachments_load("");assert(list && cJSON_GetArraySize(list)==0);cJSON_Delete(list);
 bytes=attachment_read("input.png",&info);assert(bytes && info.png && info.width==2 && info.height==2);
 printf("%08lx\n",info.crc);free(bytes);
 assert(!attachment_read("missing.png",&info));
 assert(save_text(".agent-images.json","[\"../outside.png\"]",1024));assert(!attachments_load(""));
 assert(save_text(".agent-images.json","[\"image-0001.png\"]",1024));list=attachments_load("");assert(list);
 assert(!attachments_request("",list));cJSON_Delete(list);
 assert(save_text(".agent-images.json","[]",1024));list=attachments_load("");request=attachments_request("",list);
 assert(request && cJSON_GetArraySize(request)==0);raw=cJSON_PrintUnformatted(request);assert(!strcmp(raw,"[]"));free(raw);
 cJSON_Delete(list);cJSON_Delete(request);return 0;
}
''')
            subprocess.run(['cc','-std=c99','-Wno-deprecated-declarations','-fsanitize=address,undefined','-I'+str(root),
                            str(source),str(root/'files.c'),str(root/'workspace.c'),str(root/'vendor/cJSON.c'),'-o',str(binary)],check=True)
            out=subprocess.check_output([str(binary)],cwd=directory,text=True)
            self.assertEqual(out.strip(),f'{zlib.crc32(png()):08x}')
