"""Exercise arithmetic from unedited indirect compute methods with a minimal C++ receiver."""
from pathlib import Path
import hashlib, json, os, re, subprocess, sys, tempfile
from replay import HERE, ROOT, patch_data, check

def run(base):
    rel = 'src/nmplugin/NVMTLObjects.m'
    src = base/rel
    buf = patch_data('objects',src.name,src.read_bytes())
    check(hashlib.sha256(buf).hexdigest() == json.loads((ROOT/'metal_sources.json').read_text())[rel], 'ICB source')
    text = buf.decode().split('@implementation NVMTLIndirectCommand\n',1)[1].split('@end',1)[0]
    def body(name):
        m = re.findall(r'^- \(void\)'+name+r':[^\n]*?(\{.*?^\})',text,re.M|re.S)
        check(len(m) == 1, 'ICB method '+name)
        return m[0]
    code = ''
    for fn in ('Threads','Threadgroups'):
        code += 'void '+fn+'(MTLSize grid,MTLSize tg)'+body('concurrentDispatch'+fn)+'\n'
    code += 'void memory(uint64_t len,uint64_t i)'+body('setThreadgroupMemoryLength')+'\n'
    for snippet in ('_x5Dynamic=o->_x5Dynamic;', '_x5Dynamic=(X5Group){0};'):
        check(text.count(snippet)==1, 'ICB copy or reset')
    build = ROOT/'build'
    build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build) as d:
        tmp=Path(d)
        (tmp/'Indirect.inc').write_text(code,encoding='utf8')
        args=['-std=c++17','-O1','-Wall','-Wextra','-Werror','-I'+d,'-I'+str(ROOT)]
        if os.getenv('X5_SANITIZE')=='1':
            args+=['-fsanitize=address,undefined','-fno-sanitize-recover=all']
        exe=tmp/('icb.exe' if os.name=='nt' else 'icb')
        subprocess.run([os.getenv('CXX','clang++'),*args,HERE/'icb_replay.cpp','-o',exe],cwd=tmp,check=True,timeout=60)
        subprocess.run([exe],cwd=tmp,check=True,timeout=60)
if __name__=='__main__':run(Path(sys.argv[1]).resolve())
