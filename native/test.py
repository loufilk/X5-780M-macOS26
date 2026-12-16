"""Portable state and data tests. Executes no target code and does not open devices."""
from pathlib import Path
import tempfile,subprocess,os
HERE=Path(__file__).resolve().parent
ROOT=HERE.parent
def run():
    base=ROOT/'build'
    base.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=base) as d:
        env=dict(os.environ,TEMP=d,TMP=d,TMPDIR=d,ASAN_OPTIONS='detect_leaks=0')
        cmd=[env.get('CXX','clang++'),'-Wall','-Wextra','-Werror','-O1','-std=c++17',
             '-pthread','-I'+str(ROOT),'-I'+str(ROOT/'include')]
        if env.get('X5_SANITIZE')=='1':
            cmd+=['-fsanitize=address,undefined','-fno-sanitize-recover=all']
        exe=Path(d)/('checks.exe' if os.name=='nt' else 'checks')
        subprocess.run([*cmd,HERE/'checks.cpp','-o',exe],cwd=d,env=env,timeout=100,check=True)
        subprocess.run([exe],cwd=d,env=env,timeout=60,check=True)
        cache=Path(d)/('store.exe' if os.name=='nt' else 'store')
        subprocess.run([*cmd,HERE/'store_files.cpp','-o',cache],cwd=d,env=env,timeout=100,check=True)
        subprocess.run([cache],cwd=d,env=env,timeout=60,check=True)
if __name__=='__main__':run()
