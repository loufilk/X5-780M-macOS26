"""Rebuild the public Metal translation unit and check Objective-C method ownership."""
from pathlib import Path
import argparse, json, tempfile, subprocess, os
from apply26 import HERE, check, digest, patch_data
from metal_symbols import inspect

def stage(base,dest):
    manifest=json.loads((HERE/'metal_sources.json').read_text())
    patches={rel:tag for tag,rel in json.loads((HERE/'patches.json').read_text()).items()
             if rel.startswith('src/nmplugin/')}
    check(set(patches)<=set(manifest),'incomplete patch set')
    for rel,expected in manifest.items():
        file=Path(rel)
        check(not file.is_absolute() and '..' not in file.parts and
              dest.resolve() in (dest/file).resolve().parents,'unexpected destination')
        root=HERE if file.name.startswith('X5') and len(file.parts)==1 else base
        inp=root/file
        check(inp.resolve().is_relative_to(root.resolve()),'input escapes tree')
        buf=inp.read_bytes().replace(b'\r\n',b'\n')
        if rel in patches:buf=patch_data(patches[rel],file.name,buf)
        check(digest(buf)==expected,'content mismatch '+rel)
        target=dest/file
        target.parent.mkdir(parents=True,exist_ok=True)
        with target.open('xb') as out:out.write(buf)
    return len(manifest)

# A project regression budget for individual static frames. Clang reports
# one entry per emitted function, not the sum over a call chain.
STACK_FLAGS=['-fstack-usage','-Wframe-larger-than=16384']
def frame_report(path):
    sizes=[]
    for line in path.read_text(encoding='utf8').splitlines():
        cols=line.rsplit('\t',2)
        check(len(cols)==3 and cols[1].isdigit() and cols[2]=='static','missing or dynamic frame')
        size=int(cols[1])
        check(size<=16384,'frame exceeded 16 KiB')
        sizes.append(size)
    check(sizes and max(sizes)>0,'empty stack report')
    return dict(frames=len(sizes),largest_static_frame=max(sizes))
def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for name in ('base','sdk','include'):
        parser.add_argument(name,type=Path)
    opt=parser.parse_args()
    work=HERE/'build'
    work.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=work) as tmp:
        local=Path(tmp)
        count=stage(opt.base,local)
        obj=local/'plugin.o'
        env=dict(os.environ,TMPDIR=tmp,TEMP=tmp,TMP=tmp)
        subprocess.run([env.get('CC','clang'),'-target','x86_64-apple-macos26.0',
            '-isysroot',opt.sdk.resolve(),'-fblocks','-msse4.1','-O1','-fobjc-arc',
            '-Werror',*STACK_FLAGS,'-I'+str(opt.include.resolve()),'-c',local/'src/nmplugin/NVMTLDevice.m',
            '-o',obj],cwd=tmp,env=env,check=True)
        report=inspect(subprocess.check_output([env.get('LLVM_NM','llvm-nm'),obj],text=True))
        check(report==json.loads((HERE/'validation.json').read_text())['checks']['selectors'],
              'emitted selector counts changed')
        print(json.dumps(dict(metal_inputs=count,**report,**frame_report(obj.with_suffix('.su')))))

if __name__=='__main__':
    main()
