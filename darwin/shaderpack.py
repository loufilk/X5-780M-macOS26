"""Produce a private compile-time shader table from the three reviewed translations.
The original Metal source and translation validation live in air.py and translate.py.
"""
from pathlib import Path
import struct,sys,json,tempfile
from source import check,digest
from translate import STAGES,translate
ROOT=Path(__file__).resolve().parents[1]

def header(folder):
    code=['#pragma once','#include <stdint.h>','#include <string.h>','namespace x5shaders {']
    for label,(_,pin) in STAGES.items():
        spv=folder/(label+'.spv')
        check(spv.is_file() and 20<=spv.stat().st_size<=65536 and digest(spv)==pin,'changed '+label)
        data=spv.read_bytes()
        words=[word for word, in struct.iter_unpack('<I',data)]
        check(words[0]==0x07230203 and words[4]==0,'SPIR-V header')
        code.append('constexpr uint32_t '+label+'[]={')
        for pos in range(0,len(words),8):
            code.append('    '+','.join(hex(n)+'u' for n in words[pos:pos+8])+',')
        code.append('};')
    code.append('inline const uint32_t *find(const char *name,size_t &length){')
    for name in STAGES:
        code.append('    if(!strcmp(name,"'+name+'.spv")){length=sizeof('+name+');return '+name+';}')
    code.extend(['    length=0;return nullptr;','}','}',''])
    return '\n'.join(code)

def pack(tmp):
    proof=translate(ROOT/'X5Devices.m',tmp)
    text=header(tmp)
    path=tmp/'X5Shaders.hpp'
    with path.open('x',encoding='ascii',newline='\n') as f:f.write(text)
    proof['table']=digest(path)
    return proof
def selftest():
    base=ROOT/'build';base.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=base) as folder:
        tmp=Path(folder)
        proof=pack(tmp)
        for label in STAGES:
            path=tmp/(label+'.spv')
            raw=path.read_bytes()
            for value in (raw[:-4],raw+b'\0'*4,raw[:-1]+bytes([raw[-1]^1])):
                path.write_bytes(value)
                try:header(tmp)
                except ValueError:pass
                else:raise AssertionError('accepted changed '+label)
            path.write_bytes(raw)
        check(header(tmp)==(tmp/'X5Shaders.hpp').read_text(),'non-deterministic table')
        return dict(proof=proof,rejected=9)
if __name__=='__main__':print(json.dumps(selftest()))
