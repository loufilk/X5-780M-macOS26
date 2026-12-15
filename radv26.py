"""Materialize one RADV source file and exercise its release path with a mock kernel."""
import argparse, hashlib, os, subprocess, tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parent
REL='src/amd/common/darwin/ac_darwin_drm.c'
BASE='a9ad5bd1da7f9c0a4e3c3cf52ee6932e73cffe91a21995a951e04b1a13bf1eb3'

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('cobalt',type=Path)
    ap.add_argument('phoenix',type=Path)
    ap.add_argument('--output',type=Path)
    args=ap.parse_args()
    work=ROOT/'build'
    work.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=work) as tmp:
        here=Path(tmp)
        def run(*cmd):
            subprocess.run(cmd,cwd=here,check=True,timeout=60,env=dict(os.environ,GIT_CEILING_DIRECTORIES=str(work.resolve()),TEMP=tmp,TMP=tmp,TMPDIR=tmp))
        def apply(path):
            run('git','apply','--whitespace=nowarn','--include='+REL,path.resolve())
        for folder,count in ((args.cobalt,9),(args.phoenix,7)):
            for n in range(1,count+1):
                f,=folder.glob(f'{n:04d}-*.patch')
                apply(f)
        src=here/REL
        src.write_bytes(src.read_bytes().replace(b'\r\n',b'\n'))
        if hashlib.sha256(src.read_bytes()).hexdigest()!=BASE:
            raise ValueError('RADV baseline mismatch')
        apply(ROOT/'radv-darwin.diff')
        s=src.read_text(encoding='utf-8')
        start=s.index('acd_bo_free(acd_device_handle')
        fn='int '+s[start:s.index('\n}',start)+2]
        trial=here/'release.cpp'
        trial.write_text((ROOT/'radv_fixture.cpp').read_text().replace('/* INSERT RELEASE */',fn))
        exe=here/('release.exe' if os.name=='nt' else 'release')
        run(os.getenv('CXX','clang++'),'-std=c++17','-pthread','-Werror','-Wall','-fsanitize=address,undefined','-fno-sanitize-recover=all','-I'+str(ROOT),trial,'-o',exe)
        run(exe)
        if args.output:
            with args.output.open('xb') as f:f.write(src.read_bytes())
        print('Darwin BO release and immediate reuse checked',hashlib.sha256(src.read_bytes().replace(b'\r\n',b'\n')).hexdigest())
if __name__=='__main__':main()
