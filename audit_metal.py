"""Check a staged source tree using a user-supplied SDK and Vulkan headers."""
from pathlib import Path
import argparse, subprocess, os

def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for key in ('source','sdk','include'):
        parser.add_argument(key,type=Path)
    opt=parser.parse_args()
    source=opt.source/'src/nmplugin/NVMTLDevice.m'
    for file in (source,opt.source/'X5Metal.h',opt.include/'vulkan/vulkan.h',opt.sdk/'usr/include/stdlib.h'):
        if not file.is_file():
            parser.error('Required input missing: '+str(file))
    subprocess.run([os.getenv('CC','clang'),'-target','x86_64-apple-macos26.0',
                    '-isysroot',opt.sdk,'-fblocks','-msse4.1','-O1','-fobjc-arc',
                    '-Werror','-I'+str(opt.include),'-fsyntax-only',source],check=True)
    print('Metal SDK audit passed, warnings treated as errors')

if __name__=='__main__':
    main()
