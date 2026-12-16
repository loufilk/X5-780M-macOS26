"""Run portable checks only, without opening driver interfaces or using a VM."""
from pathlib import Path
import os, subprocess, tempfile
def main():
    root=Path(__file__).resolve().parent
    base=root/'build'
    base.mkdir(exist_ok=True)
    inc=Path(os.environ.get('X5_INCLUDE',str(root/'include')))
    with tempfile.TemporaryDirectory(dir=base) as tmp:
        env=dict(os.environ,TEMP=tmp,TMP=tmp,TMPDIR=tmp)
        def run(*args):
            subprocess.run([str(x) for x in args],cwd=tmp,env=env,check=True,timeout=90)
        def test(name,*units):
            exe=Path(tmp)/(name+('.exe' if os.name=='nt' else ''))
            flags=['-std=c++17','-pthread','-Wall','-Wextra','-Werror','-O1','-I'+str(root),'-I'+str(inc)]
            if os.environ.get('X5_SANITIZE')=='1':
                flags+=['-fsanitize=address,undefined','-fno-sanitize-recover=all']
            run(os.environ.get('CXX','clang++'),*flags,root/(name+'.cpp'),*units,'-o',exe)
            run(exe)
        test('test_x5')
        test('test_next')
        test('test_r50')
        import sys
        run(sys.executable,'-B',root/'test_io.py')
        if env.get('X5_NETWORK_ARCHIVES'):
            archives=Path(env['X5_NETWORK_ARCHIVES']).resolve(strict=True)
            run(sys.executable,'-B',root/'community/test_network.py',archives,tmp)
        run(sys.executable,'-B',root/'test_r10.py')
if __name__=='__main__':main()
