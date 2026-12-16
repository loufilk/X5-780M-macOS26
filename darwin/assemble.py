"""Cross-link the plugin and probe alongside the rebuilt RADV. No install or launch."""
from pathlib import Path
import argparse,json,os,sys,subprocess,tempfile
from integrate import prepare,guard
from pair import PLUGIN,PROBE,pair
from source import check
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
import reproduce_metal,metal_symbols

def assemble(work,base,sdk,include,dest,archive=None,metal=False,translated=False):
    check(not dest.exists(),'refuse to overwrite output')
    from transport_lock import compiled
    compiled(work)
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
        run(*cc,'-msse4.1','-O1',*reproduce_metal.STACK_FLAGS,'-I'+str(include),'-c',tmp/'src/nmplugin/NVMTLDevice.m','-o','plugin.o')
        reproduce_metal.frame_report(tmp/'plugin.su')
        selectors=metal_symbols.inspect(run('llvm-nm','plugin.o'))
        check(selectors==json.loads((ROOT/'validation.json').read_text())['checks']['selectors'],'Metal selectors')
        link('plugin.o',plugin,['Foundation','IOSurface','Metal'],'-bundle')
        from pair import probe_flags
        run(*cc,'-O2','-Wall',*probe_flags(rt),'-c',ROOT/'X5Devices.m','-o','devices.o')
        link('devices.o',rt/PROBE,['Foundation','CoreAudio','AVFoundation','CoreMedia','Metal'])
        from resources import resources,precompile
        extra={}
        if archive:extra['resources']=resources(archive,rt,tmp/'src/nmplugin/NVMTLLibraryLoad.m')
        if metal:extra['msl']=precompile(ROOT/'X5Devices.m',tmp/'msl',rt)
        guard(rt,record,files)
        from queue_probe import build as link_queue
        link_queue(rt,sdk,include)
        if translated:
            from render_probe import build as link_render
            extra['translation']=link_render(rt,sdk,include)['translation']
        # Run as a separate compiler process to avoid importing unrelated ABI helpers.
        run(sys.executable,'-B',ROOT/'native/build_startup.py',base,sdk,rt/'Startup')
        result=pair(rt,work)
        check(len(result.get('startup',{}))==4,'missing staged startup programs')
        result.update(extra)
        from abi import abi
        result['abi']=abi(base,work,sdk)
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
    ap.add_argument('--archive',type=Path,help='optional local nullarc 0.4.0-alpha archive')
    ap.add_argument('--metal',action='store_true',help='compile pinned probe library using Apple tools')
    ap.add_argument('--translated',action='store_true',help='use the local 780M profile and pinned translation to link X5Render')
    args=ap.parse_args()
    inputs=[args.work,args.base,args.sdk,args.include]
    print(json.dumps(assemble(*(p.resolve(strict=True) for p in inputs),args.dest.resolve(),
                              args.archive.resolve(strict=True) if args.archive else None,args.metal,args.translated),indent=2))
