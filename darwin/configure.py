"""Configure the Darwin ICD. No download fallback or system installation."""
from pathlib import Path
import sys,subprocess,os
from cross import generate
from source import check
OPTIONS=['--buildtype=release','-Dwerror=true','-Dcpp_link_args=-Wl,-adhoc_codesign','--wrap-mode=nofallback','-Dvulkan-drivers=amd','-Dgallium-drivers=',
    '-Dplatforms=','-Dllvm=disabled','-Dglx=disabled','-Degl=disabled','-Dgbm=disabled','-Dopengl=false',
    '-Dgles1=disabled','-Dgles2=disabled','-Dxmlconfig=disabled','-Dvalgrind=disabled',
    '-Dlibunwind=disabled','-Dzstd=disabled','-Dbuild-tests=false','-Dvulkan-layers=','-Dtools=',
    '-Dzlib=enabled','-Doptimization=2']
def setup(src,build,sdk):
    generate(sdk,build.parent)
    subprocess.run(['meson','setup',build,src,'--cross-file',build.parent/'darwin.ini',*OPTIONS],check=True)
    log=(build/'meson-logs/meson-log.txt').read_text(encoding='utf8')
    check('Header "time.h" has symbol "struct timespec" : YES' in log,'invalid Darwin capability probe')
    check('argument unused during compilation: \'-fuse-ld=lld\'' not in log,'linker flags poisoned compiler probes')
if __name__=='__main__':setup(*(Path(x).resolve() for x in sys.argv[1:]))
