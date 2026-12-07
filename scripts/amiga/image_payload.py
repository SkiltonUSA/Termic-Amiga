"""Explicit task images: bounded transfer, checked bytes and provider payloads."""
import base64
from pathlib import Path
import re
import struct
import zlib

MAX_IMAGE=524288
NAME=re.compile(r'image-[0-9]{4}\.(png|jpg)\Z')


def image_info(data):
    if not 12<=len(data)<=MAX_IMAGE:raise ValueError('Image must fit in 512 KiB')
    if data.startswith(b'\x89PNG\r\n\x1a\n') and len(data)>=33 and data[8:16]==b'\0\0\0\rIHDR':
        width,height=struct.unpack('>II',data[16:24]);mime='image/png'
    elif data.startswith(b'\xff\xd8') and data.endswith(b'\xff\xd9'):
        pos=2;width=height=0;mime='image/jpeg'
        while pos+4<len(data):
            if data[pos]!=255:raise ValueError('Invalid JPEG marker')
            while pos<len(data) and data[pos]==255:pos+=1
            if pos>=len(data):break
            marker=data[pos];pos+=1
            if marker in (217,218):break
            if marker==1 or 208<=marker<=215:continue
            if pos+2>len(data):break
            length=int.from_bytes(data[pos:pos+2],'big')
            if length<2 or length>len(data)-pos:raise ValueError('Invalid JPEG segment')
            if marker in (*range(192,196),*range(197,200),*range(201,204),*range(205,208)):
                if length<8:raise ValueError('Invalid JPEG frame')
                height,width=struct.unpack('>HH',data[pos+3:pos+7]);break
            pos+=length
    else:raise ValueError('Use a PNG or JPEG image')
    if not 1<=width<=4096 or not 1<=height<=4096 or width*height>4194304:
        raise ValueError('Image exceeds 4096 pixels per side or 4 million pixels')
    return mime,width,height


def validate_images(job):
    images=job.get('images',[])
    if not isinstance(images,list) or len(images)>2:raise ValueError('At most two image attachments')
    if images and (job.get('provider','codex') not in ('codex','claude') or job.get('protocol')!=3):
        raise ValueError('Task images require Codex/Claude and the current native worker')
    names=set()
    for item in images:
        if not isinstance(item,dict) or set(item)!= {'name','size','crc32','type'}:raise ValueError('Invalid image metadata')
        name=item['name']
        if not isinstance(name,str) or not NAME.fullmatch(name) or name in names:raise ValueError('Invalid image filename')
        names.add(name)
        if type(item['size']) is not int or not 12<=item['size']<=MAX_IMAGE:raise ValueError('Invalid image size')
        if not isinstance(item['crc32'],str) or not re.fullmatch('[0-9a-f]{8}',item['crc32']):raise ValueError('Invalid image checksum')
        if item['type']!=('image/png' if name.endswith('.png') else 'image/jpeg'):raise ValueError('Image type mismatch')
    return images


async def fetch_images(bridge,job,directory):
    from bridge_client import failed_tool_reply
    images=validate_images(job);result=[]
    if not images:return result
    root=job['workspace']
    # Never interpret an Amiga path as a host path or accept a second device.
    if not re.fullmatch(r'[A-Za-z0-9_-]+:[A-Za-z0-9_./-]+',root) or any(not part or part.startswith('.') for part in root.split(':',1)[1].split('/')):
        raise ValueError('Unsupported image Workspace path')
    for item in images:
        target=Path(directory)/item['name']
        response=await bridge.session.call_tool('amiga_pull_file',{
            'amiga_path':root.rstrip('/')+'/.attachments/'+item['name'],'local_path':str(target.resolve())},timeout=180)
        if failed_tool_reply(response):raise ConnectionError('Image transfer did not complete')
        # Verify bounded size before reading; never submit mismatched/replaced bytes.
        if target.stat().st_size!=item['size']:raise ValueError('Image changed since task launch')
        data=target.read_bytes()
        if f'{zlib.crc32(data):08x}'!=item['crc32']:raise ValueError('Image checksum changed since task launch')
        mime,_,_=image_info(data)
        if mime!=item['type']:raise ValueError('Image bytes do not match the selected format')
        result.append((mime,target))
    return result


def claude_input(prompt,images):
    content=[{'type':'image','source':{'type':'base64','media_type':mime,
              'data':base64.b64encode(path.read_bytes()).decode('ascii')}} for mime,path in images]
    content.append({'type':'text','text':prompt})
    return {'type':'user','message':{'role':'user','content':content}}


async def codex_images_supported(codex,model):
    cursor=None
    for _ in range(20):
        page=await codex.rpc('model/list',{'limit':100,**({'cursor':cursor} if cursor else {})})
        for row in page.get('data',[]):
            if model in (row.get('model'),row.get('id')):
                if 'image' not in row.get('inputModalities',[]):
                    raise ValueError('Selected Codex model does not advertise image input')
                return
        following=page.get('nextCursor')
        if not following or following==cursor:break
        cursor=following
    raise ValueError('Cannot verify image capability for the selected Codex model')
