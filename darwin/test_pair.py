"""Offline mutation tests for a fully assembled directory. Never execute its code."""
from pathlib import Path
import json,re,sys,shutil,tempfile
from pair import pair,PLUGIN,PROBE,XLATE,LIBRARY,local
from resources import LOCK,LOADER
from source import check,digest
from dispatch import required,coverage
from icd import output
from pages import verify

def verify_resources(rt):
    for name,sha in LOCK['members'].items():check(digest(local(rt,name))==sha,'upstream dependency')
    for alias in ('libvulkan.dylib','libvulkan.1.dylib'):
        check(digest(local(rt,'nvmtl/'+alias))==LOCK['members'][LOADER],'loader alias')
    check(digest(local(rt,'probe.metallib'))==LIBRARY,'Metal library')
def test(rt,work,base):
    from assemble import reproduce_metal
    expected=json.loads((rt/'pair.json').read_text())
    baseline=pair(rt,work)
    check(all(expected[k]==v for k,v in baseline.items()),'pair mismatch')
    verify_resources(rt)
    tests=0
    def reject(fn,*args):
        nonlocal tests
        try:fn(*args)
        except ValueError:tests+=1
        else:raise AssertionError('mutation accepted')
    with tempfile.TemporaryDirectory(dir=rt.parent) as name:
        tmp=Path(name)
        reproduce_metal.stage(base,tmp)
        groups=required((tmp/'src/nmplugin/nvmtl_vk.c').read_text(encoding='utf8'))
        defined=set(output('llvm-nm','-jU',rt/'nvmtl/libvulkan_radeon.dylib').splitlines())
        plugin=(rt/PLUGIN).read_bytes()
        check(coverage(groups,defined,plugin)==expected['dispatch'],'baseline')
        for fn in sum(groups.values(),[]):
            names={'_radv_'+fn,'_vk_common_'+fn}
            # Simulate absent implementations without accepting tracing wrappers.
            reject(coverage,groups,defined-names,plugin)
            key=b'vk'+fn.encode()+b'\0'
            reject(coverage,groups,defined,plugin.replace(key,b'?'*len(key)))
        tools=[('X5Queue',2),(PROBE,2),(PLUGIN,8)]
        if 'render' in expected:
            check('render' in baseline and expected['translation']['library']==LIBRARY,'missing paired render probe')
            tools.append(('X5Render',2))
        check(set(baseline['startup'])=={'X5Preflight','X5Boot','X5Mes','X5Ring'},'startup toolset')
        tools.extend(('Startup/'+k,2) for k in baseline['startup'])
        for rel,kind in tools:
            buf=bytearray((rt/rel).read_bytes())
            for index in (0,4096,len(buf)//2,len(buf)-64):
                buf[index]^=1
                reject(verify,buf,kind)
                buf[index]^=1
        copy=tmp/'copy'
        for rel in [*LOCK['members'],'nvmtl/libvulkan.dylib','nvmtl/libvulkan.1.dylib','probe.metallib']:
            dest=copy/rel
            dest.parent.mkdir(parents=True,exist_ok=True)
            shutil.copyfile(rt/rel,dest)
        verify_resources(copy)
        for path in copy.rglob('*'):
            if not path.is_file():continue
            with path.open('r+b') as f:
                byte=f.read(1)
                f.seek(0);f.write(bytes([byte[0]^1]));f.flush()
                reject(verify_resources,copy)
                f.seek(0);f.write(byte)
        verify_resources(copy)
    check(tests==255+4*int("render" in expected),'coverage')
    print('rejected',tests,'dispatch, code page and resource mutations')
if __name__=='__main__':test(*(Path(p).resolve() for p in sys.argv[1:]))
