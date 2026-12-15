"""Opt-in offscreen Windows Vulkan check. Compile only this tree's own shaders."""
import argparse,json,os,subprocess,tempfile
from pathlib import Path
ROOT=Path(__file__).resolve().parent
def main():
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('--run-vulkan',action='store_true',required=True)
    cli.parse_args()
    if os.name!='nt':raise SystemExit('Tested on Windows with the system Vulkan loader')
    root=ROOT/'build'
    root.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=root) as d:
        env=dict(os.environ,TMP=d,TEMP=d,TMPDIR=d)
        def run(*args):
            return subprocess.run(args,cwd=d,env=env,text=True,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=60,check=True).stdout
        for stage in ('comp','vert','frag'):
            run('glslangValidator','--quiet','-V','--target-env','vulkan1.1',ROOT/('probe.'+stage),'-o',stage+'.spv')
            run('spirv-val','--target-env','vulkan1.1',stage+'.spv')
        run(os.getenv('CXX','clang++'),'-std=c++17','-O2','-Wall','-Wextra','-Werror',
            '-Wno-missing-field-initializers',*(['-I'+env['X5_VULKAN_INCLUDE']] if env.get('X5_VULKAN_INCLUDE') else []),ROOT/'gpu26.cpp','-lvulkan-1','-o','gpu26.exe')
        data=json.loads(run(Path(d)/'gpu26.exe'))
        if data.get('auto') not in (32,64) or data.get('words')!=8192:raise ValueError('compute output')
        if data.get('clear_pixels')!=589824:raise ValueError('clear output')
        if data.get('draw_pixels')!=589824 or data.get('cache_imports')!=1:raise ValueError('draw output')
        print(json.dumps(data,sort_keys=True))
if __name__=='__main__':main()
