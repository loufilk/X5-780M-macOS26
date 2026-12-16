"""Compile the accelerator's actual native proxy with instrumented IOKit objects."""
from replay import HERE,ROOT,patch_data
from pathlib import Path
import os,subprocess,sys,tempfile

def run(base):
    build=ROOT/'build';build.mkdir(exist_ok=True)
    path=base/'src/phxaccel/accel/nvrm-accel.cpp'
    src=patch_data('present',path.name,path.read_bytes()).decode()
    with tempfile.TemporaryDirectory(dir=build) as d:
        tmp=Path(d)
        first=src.index('class IOAccelNMXNativeProxy :')
        last=src.index('OSDefineMetaClassAndStructors(IOAccelNMXNativeProxy',first)
        (tmp/'Proxy.inc').write_text(src[first:last],encoding='utf8')
        a=src.index('    IOService *x5NativeProvider()')
        b=src.index('    IOReturn newNativeProxy(',a)
        (tmp/'Provider.inc').write_text(src[a:b],encoding='utf8')
        env=dict(os.environ,TEMP=d,TMP=d,TMPDIR=d,ASAN_OPTIONS='detect_leaks=0',UBSAN_OPTIONS='halt_on_error=1')
        flags=['-O1','-Wall','-Wextra','-Werror','-std=c++17','-pthread','-I'+str(ROOT),'-I'+d]
        if os.getenv('X5_SANITIZE')=='1':flags+=['-fsanitize=address,undefined','-fno-sanitize-recover=all']
        exe=tmp/('proxy.exe' if os.name=='nt' else 'proxy')
        subprocess.run([env.get('CXX','clang++'),*flags,HERE/'proxy_replay.cpp','-o',exe],env=env,cwd=d,timeout=60,check=True)
        subprocess.run([exe],env=env,cwd=d,timeout=60,check=True)
if __name__=='__main__':run(Path(sys.argv[1]).resolve())
