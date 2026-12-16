"""Cross-link a single standalone macOS 26 x86_64 read-only diagnostic."""
from pathlib import Path
import argparse
import os
import struct
import subprocess
import tempfile

HERE = Path(__file__).resolve().parent
TOOLS = {'X5Roundtrip': ['CoreFoundation','CoreMedia','CoreVideo','VideoToolbox'],
         'X5Power': ['Foundation','IOKit'], 'X5Peer': [], 'X5VideoCaps': ['VideoToolbox','CoreMedia','CoreFoundation'], 'X5Sound': ['Foundation','CoreAudio','AVFoundation']}


def build(sdk, output, name):
    if name not in TOOLS or not sdk.is_dir() or not output.is_dir():
        raise ValueError('unknown tool or missing directory')
    dst = output/name
    if dst.exists():
        raise FileExistsError(dst)
    with tempfile.TemporaryDirectory(dir=output) as folder:
        def run(*args):
            subprocess.run(args, cwd=folder, check=True, timeout=90)
        objects=['probe.o']
        if name=='X5Roundtrip':
            objects=['encode.o','roundtrip.o','-lc++']
            for src,obj in zip([HERE.parent/'X5Encode.cpp',HERE/'X5Roundtrip.cpp'],objects):
                run(os.getenv('CXX','clang++'),'-target','x86_64-apple-macos26.0','-isysroot',sdk,
                    '-nostdinc++','-isystem',sdk/'usr/include/c++/v1','-std=c++17',
                    '-Wall','-Wextra','-Werror','-O2','-c',src,'-o',obj)
        else:
            run(os.getenv('CC','clang'),'-target','x86_64-apple-macos26.0','-isysroot',sdk,
            '-Wall','-Wextra','-Werror','-O2','-fobjc-arc','-fblocks',
            '-c',(HERE.parent if name=='X5Power' else HERE)/(name+'.m'),'-o','probe.o')
        run(os.getenv('LD64','ld64.lld'),'-arch','x86_64','-platform_version','macos','26.0','26.1',
            '-syslibroot',sdk,'-L'+str(sdk/'usr/lib'),'-F'+str(sdk/'System/Library/Frameworks'),
            '-lSystem','-lobjc',*[a for fw in TOOLS[name] for a in ('-framework',fw)],
            *objects,'-o',name)
        image=Path(folder)/name
        magic,cpu,sub,kind=struct.unpack_from('<4I',image.read_bytes())
        if (magic,cpu,sub & 0xffffff,kind) != (0xfeedfacf,0x1000007,3,2):
            raise ValueError('unexpected target')
        image.rename(dst)
        print(name, dst.stat().st_size, 'bytes, x86_64 macOS, not run')


if __name__ == '__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('sdk',type=Path)
    ap.add_argument('output',type=Path)
    ap.add_argument('name',choices=TOOLS)
    args=ap.parse_args()
    build(args.sdk.resolve(),args.output.resolve(),args.name)
