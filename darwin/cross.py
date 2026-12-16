"""Generate a Darwin cross file using a user-supplied SDK and LLVM tools."""
import sys,shutil,subprocess,os,json,re
from pathlib import Path
def generate(sdk,base):
    sdk=sdk.resolve(strict=True)
    s=sdk.as_posix()
    if "'" in s+base.as_posix():raise ValueError('single quote in paths')
    version=re.search(r'^#define ZLIB_VERSION\s+"(\d+\.\d+\.\d+)"',(sdk/'usr/include/zlib.h').read_text(),re.M)[1]
    pc=base/'pc'
    pc.mkdir(exist_ok=True)
    (pc/'zlib.pc').write_text(f'Name: zlib\nDescription: SDK libz\nVersion: {version}\nLibs: -lz\n')
    common=['-target','x86_64-apple-macos26.0','-isysroot',s,'--start-no-unused-arguments','-fuse-ld=lld','--end-no-unused-arguments']
    lines=['[binaries]']
    for var,tool in [('c','clang'),('cpp','clang++'),('objc','clang'),('ar','llvm-ar'),('strip','llvm-strip'),('pkg-config','pkg-config')]:
        args=[Path(shutil.which(tool)).as_posix()]
        if var in ['c','cpp','objc']:args+=common
        if var=='cpp':args+=['-nostdinc++','-isystem',s+'/usr/include/c++/v1']
        lines.append(var+' = '+repr(args))
    lines+=['[properties]','needs_exe_wrapper = true',"pkg_config_libdir = '"+pc.as_posix()+"'",
        '[host_machine]',"system = 'darwin'","cpu_family = 'x86_64'","cpu = 'x86_64'","endian = 'little'"]
    (base/'darwin.ini').write_text('\n'.join(lines)+'\n',encoding='utf8')
if __name__=='__main__':generate(Path(sys.argv[1]),Path(sys.argv[2]).resolve())
