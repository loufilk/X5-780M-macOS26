"""Offline host tests. Optionally link five x86_64 programs; never execute target code."""
from pathlib import Path
import argparse
import hashlib
import json
import os
import subprocess
import sys
import tempfile

from architecture import inventory
from build import build, TOOLS

HERE=Path(__file__).resolve().parent


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--sdk',type=Path)
    p.add_argument('--out',type=Path)
    p.add_argument('--runtime',type=Path)
    args=p.parse_args()
    if bool(args.sdk)!=bool(args.out):
        p.error('supply --sdk and --out together')
    if sys.flags.optimize:
        p.error('run with Python assertions enabled')
    if args.out:
        args.out=args.out.resolve()
        args.out.mkdir(exist_ok=False)
    base=HERE.parent/'build'
    base.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=base) as tmp:
        work=Path(tmp)
        env=dict(os.environ,TEMP=tmp,TMP=tmp,TMPDIR=tmp,PYTHONDONTWRITEBYTECODE='1')
        def run(*command):
            subprocess.run(command,cwd=tmp,env=env,check=True,timeout=120)
        for name in ('peer','stereo','architecture'):
            run(sys.executable,'-B',HERE/('test_'+name+'.py'))
        run(sys.executable,'-B',HERE/'services.py','--selftest')
        run(sys.executable,'-B',HERE.parent/'darwin/batch.py','--selftest')
        exe=work/('pattern.exe' if os.name=='nt' else 'pattern')
        run(os.environ.get('CXX','clang++'),'-std=c++17','-O1','-Wall','-Wextra','-Werror',
            '-fsanitize=address,undefined','-fno-sanitize-recover=all',HERE/'test_pattern.cpp','-o',exe)
        run(exe)
    expected=json.loads((HERE.parent/'docs/arch-R590.json').read_bytes())
    if args.out:
        for name in TOOLS:
            build(args.sdk.resolve(),args.out,name)
        if inventory(args.out)!=expected['diagnostics']:
            raise ValueError('diagnostic target inventory changed')
        print(json.dumps({name:hashlib.sha256((args.out/name).read_bytes()).hexdigest()
                          for name in sorted(TOOLS)},sort_keys=True))
    if args.runtime:
        if inventory(args.runtime)!=expected['runtime']:
            raise ValueError('runtime target inventory changed')
        print('Target metadata matched. This is not a code signature or runtime test.')


if __name__=='__main__':
    main()
