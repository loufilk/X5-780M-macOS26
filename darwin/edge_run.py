"""Opt-in 3D AIR reference on the Windows AMD Vulkan driver for device 1002:1900."""
import argparse,json,os,subprocess,tempfile
from pathlib import Path
from edge import compile_edge,ROOT,MODULE
from source import check,digest

def verify(work,include):
    proof=compile_edge(work)
    env=dict(os.environ,TEMP=str(work),TMP=str(work),TMPDIR=str(work))
    env.pop('X5_TEST_COMPUTE',None)
    binary=work/'edge.exe'
    args=[env.get('CXX','clang++'),'-std=c++17','-O2','-Wall','-Wextra','-Werror','-Wno-missing-field-initializers',
          '-I'+str(ROOT),'-I'+str(include),ROOT/'native/edge_trial.cpp','-lvulkan-1','-o',binary]
    subprocess.run(args,cwd=work,env=env,timeout=90,check=True)
    rows=[]
    for dedicated in (False,True):
        options=dict(env)
        if dedicated:options['X5_TEST_COMPUTE']='1'
        check(digest(work/'edge.spv')==MODULE,'changed edge module')
        run=subprocess.run([binary],cwd=work,env=options,timeout=60,capture_output=True,text=True)
        check(not run.returncode,run.stderr[-1500:])
        row=json.loads(run.stdout)
        check(row==dict(grids=6,variants=24,dispatches=24,positions=9641,bytes=3326976,dedicated=dedicated),'3D readback totals')
        rows.append(row)
    return dict(backend='Windows Vulkan',macos_executed=False,spv=proof['spv'],direct=rows)
if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--run-vulkan',action='store_true',required=True)
    parser.add_argument('include',type=Path)
    cfg=parser.parse_args()
    check(os.name=='nt','Windows only')
    base=ROOT/'build';base.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=base) as name:print(json.dumps(verify(Path(name),cfg.include.resolve())))
