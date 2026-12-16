"""Windows reference only. opt-in Metal source to Vulkan readback on Phoenix."""
from translate import translate
from source import check
from pathlib import Path
import argparse,json,os,subprocess,tempfile
ROOT=Path(__file__).resolve().parent.parent
def trial(tmp):
    proof=translate(ROOT/'X5Devices.m',tmp)
    env=dict(os.environ,TMP=str(tmp),TEMP=str(tmp),TMPDIR=str(tmp))
    env.pop('X5_TEST_COMPUTE',None)
    args=['-I'+env['X5_VULKAN_INCLUDE']] if env.get('X5_VULKAN_INCLUDE') else []
    subprocess.run([env.get('CXX','clang++'),'-std=c++17','-O2','-Wall','-Wextra','-Werror','-DX5_AIR',
        '-Wno-missing-field-initializers','-I'+str(ROOT),*args,ROOT/'gpu26.cpp','-lvulkan-1','-o','trial.exe'],
        env=env,cwd=tmp,check=True,timeout=90)
    result=json.loads(subprocess.check_output([tmp/'trial.exe'],env=env,cwd=tmp,timeout=60))
    check(result==dict(cache_imports=1,draw_pixels=589824,clear_pixels=589824,words=8192,
                       metal_simd=32,requested32_passed=True,requested64_passed=True),'readback failed')
    dual=json.loads(subprocess.check_output([tmp/'trial.exe'],env={**env,'X5_TEST_COMPUTE':'1'},cwd=tmp,timeout=60))
    check(dual==result,'dedicated compute readback failed')
    return dict(backend='Windows Vulkan',translation=proof,result=result,dedicated=dual)
if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--run-vulkan',action='store_true',required=True)
    cli.parse_args()
    check(os.name=='nt','Windows only')
    base=ROOT/'build';base.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=base) as tmp:
        print(json.dumps(trial(Path(tmp))))
