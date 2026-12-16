"""Windows reference only. opt-in Metal source to Vulkan readback on Phoenix."""
from translate import translate
from source import check
from pathlib import Path
import argparse,json,os,subprocess,tempfile
ROOT=Path(__file__).resolve().parent.parent
def trial(tmp,plugin=None,proof=None):
    if proof is None:proof=translate(ROOT/'X5Devices.m',tmp)
    env=dict(os.environ,TMP=str(tmp),TEMP=str(tmp),TMPDIR=str(tmp))
    env.pop('X5_TEST_COMPUTE',None)
    args=['-I'+env['X5_VULKAN_INCLUDE']] if env.get('X5_VULKAN_INCLUDE') else []
    if plugin:
        import sys
        sys.path.insert(0,str(ROOT/'native'))
        from metal_queue import compile_queue
        env.pop('NVRM_FLUSH_TIMEOUT_MS',None)
        obj=compile_queue(plugin,Path(env['X5_VULKAN_INCLUDE']),tmp,env,[])
        args+=['-DX5_PLUGIN_QUEUE','-pthread',obj]
    subprocess.run([env.get('CXX','clang++'),'-std=c++17','-O2','-Wall','-Wextra','-Werror','-DX5_AIR',
        '-Wno-missing-field-initializers','-I'+str(ROOT),*args,ROOT/'gpu26.cpp','-lvulkan-1','-o','trial.exe'],
        env=env,cwd=tmp,check=True,timeout=90)
    def run(options):
        import re
        p=subprocess.run([tmp/'trial.exe'],env={**env,**options},cwd=tmp,timeout=60,capture_output=True,text=True)
        check(not p.returncode,p.stderr[-1200:])
        pools=re.findall(r'X5 NVMTL pools (\d+) reused (\d+) drained (\d+)',p.stderr)
        check(re.findall(r'X5 NVMTL clipped (\d+)',p.stderr)==(['16'] if plugin else []),'missing plugin clips')
        check(re.findall(r'X5 NVMTL draws (\d+)',p.stderr)==(['16'] if plugin else []),'plugin draw routing')
        check(re.findall(r'X5 NVMTL readbacks (\d+)',p.stderr)==(['32'] if plugin else []),'plugin readback routing')
        check(re.findall(r'X5 NVMTL transfers (\d+)',p.stderr)==(['32'] if plugin else []),'plugin transfer routing')
        check(re.findall(r'X5 NVMTL dispatches (\d+)',p.stderr)==(['3'] if plugin else []),'plugin dispatch routing')
        check(re.findall(r'X5 NVMTL regions (\d+)',p.stderr)==(['16'] if plugin else []),'plugin region routing')
        expected=('35','33','2') if options else ('35','34','1')
        check(pools==([expected] if plugin else []),'unexpected command pool lifetime')
        calls=[int(n) for n in re.findall(r'X5 NVMTL queue (\d+)',p.stderr)]
        check(calls==(list(range(1,36)) if plugin else []),'unexpected plugin submit trace '+str(calls[-3:]))
        return json.loads(p.stdout)
    result=run({})
    check(result==dict(cache_imports=1,draw_pixels=589824,clear_pixels=589824,words=8192,
                       raster_pixels=240687,guard_bytes=1196032,roundtrip_pixels=1179648,metal_simd=32,requested32_passed=True,requested64_passed=True),'readback failed')
    dual=run({'X5_TEST_COMPUTE':'1'})
    check(dual==result,'dedicated compute readback failed')
    if plugin:
        # Reuse one compiled shader set for both execution paths.
        direct=trial(tmp,None,proof)
        check(result==direct['result'] and dual==direct['dedicated'],'plugin versus direct mismatch')
    return dict(backend='Windows Vulkan',plugin_regions=32 if plugin else 0,plugin_submits=70 if plugin else 0,
                plugin_pools=dict(allocated_buffers=70,pool_reuses=67,pools_destroyed=3) if plugin else None,direct_control=bool(plugin),
                translation=proof,result=result,dedicated=dual)
if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--run-vulkan',action='store_true',required=True)
    cli.add_argument('--plugin-base',type=Path,help='nullarc source for NVMTL queue dispatch')
    cfg=cli.parse_args()
    check(os.name=='nt','Windows only')
    base=ROOT/'build';base.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=base) as tmp:
        print(json.dumps(trial(Path(tmp),cfg.plugin_base.resolve() if cfg.plugin_base else None)))
