"""Derive firmware payload checks from the pinned local archive, without extracting or loading firmware."""
from pathlib import Path
import sys,json,hashlib,zipfile,zlib
ROOT=Path(__file__).resolve().parents[1]
def slices(path):
    manifest=json.loads((ROOT/'firmware26.json').read_text())
    with path.open('rb') as stream:
        if hashlib.file_digest(stream,'sha256').hexdigest()!=manifest['archive']:raise ValueError('archive')
        files=[]
        with zipfile.ZipFile(stream) as z:
            for name,digest in manifest['files'].items():
                data=z.read('nullarc-0.4.0-alpha/gpu/fw/'+name)
                if hashlib.sha256(data).hexdigest()!=digest:raise ValueError(name)
                files.append(data)
        order=[[8,256,2304,0x20,0],*manifest['loads']]
        if len(files)!=9 or len(order)!=18:raise ValueError('order')
        for i,offset,n,kind,dst in order:
            data=files[i][offset:offset+n]
            if n!=len(data) or not n or (n|dst)&3:raise ValueError('span')
            yield kind,dst,data
def table(path):
    body=['#pragma once','#include <stdint.h>','namespace x5 {',
          '// CRC checks are for staged data integrity. The source archive is independently SHA-256 pinned.',
          'struct Payload { uint32_t kind,offset,size,crc; };','static constexpr Payload payloads[]={']
    for kind,dst,data in slices(path):
        body.append(f'    {{{kind}u,0x{dst:x}u,{len(data)}u,0x{zlib.crc32(data):08x}u}},')
    return '\n'.join([*body,'};','static_assert(sizeof(payloads)/sizeof(*payloads)==18);','}',''])
if __name__=='__main__':
    path=Path(sys.argv[1])
    import pins
    pins.check(path)
    if table(path)!=(ROOT/'X5Payloads.hpp').read_text():raise ValueError('payload metadata drift')
    print('Checked TOC and 17 ordered payloads against nine SHA-256 pins')
    import os,subprocess,tempfile
    folder=ROOT/'build'
    folder.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=folder) as tmp:
        env=dict(os.environ,TEMP=tmp,TMP=tmp,TMPDIR=tmp,ASAN_OPTIONS='detect_leaks=0')
        exe=Path(tmp)/('boot.exe' if os.name=='nt' else 'boot')
        sanitize=['-fsanitize=address,undefined','-fno-sanitize-recover=all'] if env.get('X5_SANITIZE')=='1' else []
        subprocess.run([env.get('CXX','clang++'),'-std=c++17','-O2','-Wall','-Wextra','-Werror',*sanitize,
                        '-I'+str(ROOT),ROOT/'native/test_boot.cpp','-o',exe],cwd=tmp,env=env,timeout=90,check=True)
        subprocess.run([exe],input=b''.join(p for _,_,p in slices(path)),cwd=tmp,env=env,timeout=60,check=True)
