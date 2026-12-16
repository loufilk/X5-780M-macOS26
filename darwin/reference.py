"""Explicit offscreen reference on the Windows AMD driver. Never uses the test ICD."""
from pathlib import Path
import os,subprocess,tempfile,argparse,sys,re
from source import check
ROOT=Path(__file__).resolve().parents[1]
def run(include,base=None):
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
        if base:
            sys.path.insert(0,str(ROOT/'native'))
            from metal_queue import compile_queue
            flags=['-fsanitize=address,undefined','-fno-sanitize-recover=all'] if os.getenv('X5_SANITIZE')=='1' else []
            env.update(ASAN_OPTIONS='detect_leaks=0',UBSAN_OPTIONS='halt_on_error=1')
            obj=compile_queue(base,include,Path(tmp),env,flags)
            plugin=Path(tmp)/'planes.exe'
            subprocess.run(['clang++','-std=c++17','-Wall','-Wextra','-Werror','-Wno-missing-field-initializers',
                            '-O1',*flags,'-municode','-DX5_REFERENCE','-DX5_PLANE_PLUGIN',
                            '-I'+str(include),'-I'+str(ROOT),ROOT/'native/queue.cpp',obj,'-pthread','-o',plugin],
                           cwd=tmp,env=env,check=True,timeout=90)
            result=subprocess.run([plugin,'--volume-reference'],env=env,cwd=tmp,timeout=45,capture_output=True,text=True)
            log=result.stderr
            check(result.returncode==0 and 'AddressSanitizer' not in log and 'runtime error:' not in log and
                  re.findall(r'X5 NVMTL queue (\d+)',log)==['1','2','3','4'] and
                  'Windows reference driver 1' in log and 'Four image cases, 4437 payload bytes, 61099 unchanged bytes' in log and
                  log.count('X5 NVMTL plane uploads 12 readbacks 12 pools 1')==1,log[-1300:])
            print('Windows NVMTL C paths matched all four direct texture cases')
if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--run-vulkan',action='store_true',required=True)
    p.add_argument('include',type=Path)
    p.add_argument('--plugin-base',type=Path,help='nullarc source for the NVMTL texture control')
    a=p.parse_args()
    run(a.include.resolve(),a.plugin_base.resolve() if a.plugin_base else None)
