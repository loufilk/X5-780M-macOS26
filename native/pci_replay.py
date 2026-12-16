"""Host-only test of the patched IOKit service lifecycle. No device access."""
from replay import HERE,ROOT,prepare,method,check
from pathlib import Path
import os,re,subprocess,sys,tempfile

def run(base):
    output=ROOT/'build';output.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output) as name:
        tmp=Path(name)
        src=prepare(base,tmp)
        version=re.findall(r'^#define PHX_KEXT_BUILD \d+u',src,re.M)
        check(len(version)==1,'build number')
        methods=['start','stop','free','readFbLayout','setPowerState','x5ArmTick','x5CancelTick','hangTick','deferClient','reapClients']
        body=version+[method(src,key) for key in methods]
        (tmp/'Service.inc').write_text('\n'.join(body)+'\n',encoding='utf8')
        start=src.index('    bool x5WakeBar(')
        end=src.index('    x5::MesOwner x5Mes;',start)
        (tmp/'Windows.inc').write_text(src[start:end],encoding='utf8')
        env=dict(os.environ,TEMP=name,TMP=name,TMPDIR=name,ASAN_OPTIONS='detect_leaks=0',UBSAN_OPTIONS='halt_on_error=1')
        flags=['-std=c++17','-O1','-Wall','-Wextra','-Werror','-fno-omit-frame-pointer',
               '-I'+name,'-I'+str(ROOT),'-I'+str(tmp/'src'),'-I'+str(tmp/'src/phxbringup')]
        if os.getenv('X5_SANITIZE')=='1':flags+=['-fsanitize=address,undefined','-fno-sanitize-recover=all']
        exe=tmp/('service.exe' if os.name=='nt' else 'service')
        subprocess.run([env.get('CXX','clang++'),*flags,HERE/'pci_replay.cpp','-o',exe],env=env,cwd=tmp,check=True,timeout=90)
        subprocess.run([exe],cwd=tmp,env=env,timeout=45,check=True)
if __name__=='__main__':run(Path(sys.argv[1]).resolve())
