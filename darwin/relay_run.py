"""Optional Windows AMD Vulkan validation. Never touches an installed macOS component."""
import argparse,json,os,subprocess,tempfile
from pathlib import Path
from source import check,digest
from relay import compile_relay,ROOT,MODULE
from translate import STAGES,translate

def reference(tmp,include):
    profile=translate(ROOT/'X5Devices.m',tmp)
    compile_relay(tmp,profile)
    env={k:v for k,v in os.environ.items() if not k.upper().startswith(('RADV_','MESA_','X5_','VK_','AMD_'))}
    env.update(TEMP=str(tmp),TMP=str(tmp),TMPDIR=str(tmp),XDG_CACHE_HOME=str(tmp))
    exe=tmp/'relay.exe'
    subprocess.run([env.get('CXX','clang++'),'-std=c++17','-O2','-Werror','-Wall','-Wextra',
                    '-Wno-missing-field-initializers','-I'+str(ROOT),'-I'+str(include),
                    ROOT/'native/relay_trial.cpp','-lvulkan-1','-lbcrypt','-o',exe],
                   cwd=tmp,env=env,timeout=90,check=True)
    pins={k:v[1] for k,v in STAGES.items()}
    pins.update(relay=MODULE)
    def trial(operation,compute):
        for k,pin in pins.items():
            check(digest(tmp/(k+'.spv'))==pin,'changed shader '+k)
        options=dict(env)
        if compute:options['X5_TEST_COMPUTE']='1'
        result=subprocess.run([exe,operation],cwd=tmp,env=options,capture_output=True,text=True,timeout=60)
        check(not result.returncode,result.stderr[-1000:])
        return json.loads(result.stdout)
    records=[trial('--arguments',flag) for flag in (False,True)]
    check(records==[dict(engine=name,records=48,bytes=3326976) for name in ('graphics','compute')],
          'producer output')
    return dict(backend='Windows AMD Vulkan',macos_executed=False,module=MODULE,producer=records)

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--run-vulkan',required=True,action='store_true')
    parser.add_argument('include',type=Path)
    args=parser.parse_args()
    check(os.name=='nt','Windows only')
    build=ROOT/'build';build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build) as d:
        print(json.dumps(reference(Path(d),args.include.resolve())))
