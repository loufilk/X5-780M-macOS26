"""Compare the Metal mandatory lookup list with defined RADV and common Mesa implementations."""
import re,collections,sys,json
from pathlib import Path
from source import normalized,check
from icd import output

def required(text):
    groups={'global':['CreateInstance']}
    for tag,which in [('INSTANCE','I'),('DEVICE','D')]:
        check(tag+'_FNS(LOAD_'+which+')' in text,'missing required lookup')
        body=re.search(r'^#define '+tag+r'_FNS\(X\)(.*)$',text.replace('\\\n',' '),re.M)
        check(body is not None,'missing group')
        names=re.findall(r'X\(vk(\w+)\)',body[1])
        check(names and not re.sub(r'X\(vk\w+\)','',body[1]).strip(),'unrecognized lookup syntax')
        groups[tag.lower()]=names
    names=sum(groups.values(),[])
    check(len(set(names))==len(names)==108,'changed dispatch surface')
    return groups
def binding_header(groups):
    lines=['// SPDX-License-Identifier: MIT','// Generated from the mandatory NVMTL lookup groups by darwin/dispatch.py.',
           '#pragma once','static inline bool x5_bindings(VkInstance inst,VkDevice dev,',
           '        PFN_vkGetInstanceProcAddr gipa,PFN_vkGetDeviceProcAddr gdpa){',
           '    if(!inst || !dev || !gipa || !gdpa)return false;']
    for scope,fn in [('global','gipa(nullptr'),('instance','gipa(inst'),('device','gdpa(dev')]:
        for name in groups[scope]:
            lines.append('    if(!'+fn+',"vk'+name+'")){fprintf(stderr,"Missing vk'+name+'\\n");return false;}')
    lines.extend(['    return true;','}',''])
    return '\n'.join(lines)

def coverage(groups,defined,plugin):
    names=sum(groups.values(),[])
    resolved={}
    for fn in names:
        check(b'vk'+fn.encode()+b'\0' in plugin,'missing plugin lookup vk'+fn)
        for prefix in ('radv','vk_common'):
            if '_'+prefix+'_'+fn in defined:
                resolved[fn]=prefix
                break
        check(fn in resolved,'no implementation for vk'+fn)
    return dict(by_scope={k:len(v) for k,v in groups.items()},by_provider=dict(collections.Counter(resolved.values())))
def audit(src,driver,plugin):
    lock=Path(__file__).resolve().parents[1]/'metal_sources.json'
    check(normalized(src)==json.loads(lock.read_text())['src/nmplugin/nvmtl_vk.c'],'lookup source drift')
    groups=required(src.read_text(encoding='utf8'))
    check((lock.parent/'native/MetalCalls.hpp').read_text()==binding_header(groups),'lookup client drift')
    # -U excludes undefined imports, including Mesa weak declarations and trampolines.
    symbols=set(output('llvm-nm','-jU',driver).splitlines())
    return coverage(groups,symbols,plugin.read_bytes())
if __name__=='__main__':print(json.dumps(audit(*(Path(x) for x in sys.argv[1:]))))
