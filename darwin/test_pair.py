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
def check_runtime(rt,expected,observed):
    from copy import deepcopy
    from check26 import match_report,runtime_only
    result=runtime_only(rt)
    check(result['files']==21 and result['exports']==23 and not result['macOS_executed'],'offline audit')
    cases=[('driver','exports',22),('driver','exports',23.0),('driver','strong_dynamic',False),
           ('driver','imports',{}),('driver','libraries',[]),('driver','manifest',''),
           ('queue','icd',''),('render','icd',''),('probe','pages',0),('plugin','pages',0),
           ('msl','library',''),('translation','library',''),('translation','source',''),
           ('translation','compiler','')]
    cases.extend(('translation',key,'') for key in ('air','edge_air','relay_air','relay_source','relay','edge_source','edge','table','vert','frag','comp'))
    cases.extend((k,'sha256','') for k in ('driver','queue','render','probe','plugin'))
    cases.extend(('startup',k,{}) for k in observed['startup'])
    rejected=0
    for group,field,value in cases:
        row=deepcopy(expected)
        row[group][field]=value
        try:match_report(row,observed)
        except ValueError:rejected+=1
        else:raise AssertionError('accepted '+group+' '+field)
    print('Runtime audit checked',result['files'],'files and rejected',rejected,'metadata mutations')

def test(rt,work,base):
    from assemble import reproduce_metal
    expected=json.loads((rt/'pair.json').read_text())
    baseline=pair(rt,work)
    check(all(expected[k]==v for k,v in baseline.items()),'pair mismatch')
    verify_resources(rt)
    if 'render' in expected and 'msl' in expected:
        check_runtime(rt,expected,baseline)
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
