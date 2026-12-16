"""Explicit offscreen reference on the Windows AMD driver. Never uses the test ICD."""
from pathlib import Path
import os,subprocess,tempfile,argparse
from source import check
ROOT=Path(__file__).resolve().parents[1]
def run(include):
    check(os.name=='nt','Windows only')
    root=ROOT/'build'
    root.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=root) as tmp:
        env={k:v for k,v in os.environ.items() if not k.upper().startswith(('RADV_','MESA_','X5_','VK_','AMD_'))}
        env.update(TEMP=tmp,TMP=tmp,TMPDIR=tmp,XDG_CACHE_HOME=tmp)
        exe=Path(tmp)/'reference.exe'
        subprocess.run(['clang++','-O2','-std=c++17','-Wall','-Wextra','-Werror','-Wno-missing-field-initializers',
                        '-municode','-DX5_REFERENCE','-I'+str(include),'-I'+str(ROOT),ROOT/'native/queue.cpp','-o',exe],
                       env=env,cwd=tmp,check=True,timeout=90)
        for case in ('--reference','--dual-reference','--soak-reference','--volume-reference'):
            subprocess.run([exe,case],env=env,cwd=tmp,check=True,timeout=30)
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--run-vulkan',action='store_true',required=True)
    p.add_argument('include',type=Path)
    run(p.parse_args().include.resolve())
