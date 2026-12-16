"""Cross-link the plugin and probe alongside the rebuilt RADV. No install or launch."""
from pathlib import Path
import argparse,json,os,sys,subprocess,tempfile
from integrate import prepare,guard
from pair import PLUGIN,PROBE,pair
from source import check
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
import reproduce_metal,metal_symbols

def assemble(work,base,sdk,include,dest):
    check(not dest.exists(),'refuse to overwrite output')
    dest.parent.mkdir(parents=True,exist_ok=True)
    with tempfile.TemporaryDirectory(dir=dest.parent) as tmp:
        tmp=Path(tmp)
        rt=tmp/'Runtime'
        files={}
        record=prepare(work,rt,files)
        plugin=rt/PLUGIN
        plugin.parent.mkdir(parents=True)
        count=reproduce_metal.stage(base,tmp)
        env=dict(os.environ,TMP=str(tmp),TEMP=str(tmp),TMPDIR=str(tmp))
        def run(*args):
            return subprocess.run(args,env=env,cwd=tmp,stdout=subprocess.PIPE,check=True,text=True,timeout=180).stdout
        def link(obj,dst,frameworks,*extra):
            run(env.get('LD64','ld64.lld.exe' if os.name=='nt' else 'ld64.lld'),'-arch','x86_64',
                '-platform_version','macos','26.0','26.1','-syslibroot',sdk,
                '-L'+str(sdk/'usr/lib'),'-F'+str(sdk/'System/Library/Frameworks'),
                '-lSystem','-framework','CoreFoundation','-framework','IOKit','-adhoc_codesign',
                *extra,'-lobjc',*[x for fw in frameworks for x in ('-framework',fw)],obj,'-o',dst.relative_to(tmp).as_posix())
        cc=[env.get('CC','clang'),'-target','x86_64-apple-macos26.0','-isysroot',sdk,'-fblocks','-fobjc-arc','-Werror']
        run(*cc,'-msse4.1','-O1','-I'+str(include),'-c',tmp/'src/nmplugin/NVMTLDevice.m','-o','plugin.o')
        selectors=metal_symbols.inspect(run('llvm-nm','plugin.o'))
        check(selectors==json.loads((ROOT/'validation.json').read_text())['checks']['selectors'],'Metal selectors')
        link('plugin.o',plugin,['Foundation','IOSurface','Metal'],'-bundle')
        run(*cc,'-O2','-Wall','-c',ROOT/'X5Devices.m','-o','devices.o')
        link('devices.o',rt/PROBE,['Foundation','CoreAudio','AVFoundation','CoreMedia','Metal'])
        guard(rt,record,files)
        result=pair(rt,work)
        import dispatch
        result.update(dispatch=dispatch.audit(tmp/'src/nmplugin/nvmtl_vk.c',rt/'nvmtl/libvulkan_radeon.dylib',plugin))
        result.update(metal_inputs=count,selectors=selectors)
        (rt/'pair.json').write_text(json.dumps(result,indent=2)+'\n',newline='\n')
        check(not dest.exists(),'destination appeared')
        rt.rename(dest)
        return result
if __name__=='__main__':
    ap=argparse.ArgumentParser(description=__doc__)
    for arg in ('work','base','sdk','include','dest'):ap.add_argument(arg,type=Path)
    args=ap.parse_args()
    print(json.dumps(assemble(*(path.resolve() for path in vars(args).values())),indent=2))
