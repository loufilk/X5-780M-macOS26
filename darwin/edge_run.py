"""Opt-in 3D AIR reference on the Windows AMD Vulkan driver for device 1002:1900."""
import argparse,json,os,re,subprocess,sys,tempfile
from pathlib import Path
from edge import compile_edge,ROOT,MODULE
from source import check,digest
sys.path.insert(0,str(ROOT/'native'))
from edge_oracle import digests

def execute(work,include,plugin=None):
    env=dict(os.environ,TEMP=str(work),TMP=str(work),TMPDIR=str(work))
    env.pop('X5_TEST_COMPUTE',None)
    binary=work/('edge-plugin.exe' if plugin else 'edge.exe')
    extra=[]
    if plugin:
        sys.path.insert(0,str(ROOT/'native'))
        from metal_queue import compile_queue
        env.pop('NVRM_FLUSH_TIMEOUT_MS',None)
        obj=compile_queue(plugin,include,work,env,['-DX5_EDGE_QUEUE'])
        extra=['-DX5_PLUGIN_QUEUE','-pthread',obj]
    args=[env.get('CXX','clang++'),'-std=c++17','-O2','-Wall','-Wextra','-Werror','-Wno-missing-field-initializers',
          '-I'+str(ROOT),'-I'+str(include),*extra,ROOT/'native/edge_trial.cpp','-lvulkan-1','-lbcrypt','-o',binary]
    subprocess.run(args,cwd=work,env=env,timeout=90,check=True)
    rows=[]
    for dedicated in (False,True):
        options=dict(env)
        if dedicated:options['X5_TEST_COMPUTE']='1'
        check(digest(work/'edge.spv')==MODULE,'changed edge module')
        run=subprocess.run([binary],cwd=work,env=options,timeout=60,capture_output=True,text=True)
        check(not run.returncode,run.stderr[-1500:])
        calls=re.findall(r'X5 NVMTL queue (\d+)',run.stderr)
        check(calls==([str(i) for i in range(1,7)] if plugin else []),'edge submit trace')
        row=json.loads(run.stdout)
        check(row==dict(grids=6,variants=24,dispatches=78 if plugin else 24,positions=9641,bytes=3326976,dedicated=dedicated,grid_sha256=list(digests())),'3D readback totals')
        rows.append(row)
    return rows
def verify(work,include,plugin=None):
    proof=compile_edge(work)
    direct=execute(work,include)
    replay=execute(work,include,plugin) if plugin else []
    if plugin:check([dict(row,dispatches=24) for row in replay]==direct,'edge route mismatch')
    return dict(backend='Windows Vulkan',macos_executed=False,spv=proof['spv'],direct=direct,plugin=replay)
if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--run-vulkan',action='store_true',required=True)
    parser.add_argument('include',type=Path)
    parser.add_argument('--plugin-base',type=Path)
    cfg=parser.parse_args()
    check(os.name=='nt','Windows only')
    base=ROOT/'build';base.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=base) as name:print(json.dumps(verify(Path(name),cfg.include.resolve(),cfg.plugin_base.resolve() if cfg.plugin_base else None)))
