"""Build a private PE test ICD using RADV, ACO and Darwin DRM with a mock client.
On clang64 Windows only. It is not an installable driver or a macOS binary.
"""
from pathlib import Path
import argparse,os,subprocess
from source import check,extract,digest
from layers import apply
from build import extra
from configure import OPTIONS
HERE=Path(__file__).resolve().parent

def main():
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('archive','cobalt','phoenix','work'):p.add_argument(key,type=Path)
    p.add_argument('-j',type=int,default=8)
    a=p.parse_args()
    check(os.name=='nt' and 1<=a.j<=64,'use a Windows clang64 shell with one to 64 jobs')
    out=a.work.resolve()
    out.mkdir(exist_ok=False)
    tmp=out/'tmp'
    tmp.mkdir()
    os.environ.update(TEMP=str(tmp),TMP=str(tmp),TMPDIR=str(tmp),CC='clang',CXX='clang++',
                      AR='llvm-ar',XDG_CACHE_HOME=str(out/'cache'),PYTHONDONTWRITEBYTECODE='1')
    # PE/COFF and .buildid both carry a timestamp with the default LLVM linker.
    # Keep explicit caller flags intact and make clean MSYS2 builds repeatable.
    os.environ.setdefault('LDFLAGS', '-Wl,--no-insert-timestamp')
    tree=out/'mesa'
    extract(a.archive,tree)
    apply(tree,a.cobalt,a.phoenix)
    extra(tree)
    for patch in ['windows','fixture','observe','engines','bridge','bridge_wait','strict','isa','transfer_view']:
        subprocess.run(['git','-c','core.autocrlf=false','apply','--whitespace=nowarn','-'],
                       cwd=tree,input=(HERE/(patch+'.diff')).read_bytes().replace(b'\r\n',b'\n'),
                       env=dict(os.environ,GIT_CEILING_DIRECTORIES=str(out)),check=True)
    from transport_lock import verify
    verify(tree, 'windows')
    b=out/'b'
    args=[v for v in OPTIONS if not v.startswith('-Dcpp_link_args')]
    subprocess.run(['meson','setup',b,tree,*args],cwd=out,check=True)
    subprocess.run(['ninja','-C',b,'-j',str(a.j)],cwd=out,check=True)
    dll=b/'src/amd/vulkan/vulkan_radeon.dll'
    check(dll.read_bytes()[:2]==b'MZ','missing test ICD')
    exp=subprocess.check_output(['llvm-readobj','--coff-exports',dll],text=True)
    check('Name: vk_icdGetInstanceProcAddr' in exp,'missing ICD entry')
    (out/'mock.sha256').write_text(digest(dll)+'\n')
    print('Built mock-only RADV fixture',digest(dll))
if __name__=='__main__':main()
