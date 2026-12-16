"""Optional Windows AMD Vulkan validation. Never touches an installed macOS component."""
import argparse,json,os,subprocess,tempfile
from pathlib import Path
from source import check,digest
from relay import compile_relay,ROOT,MODULE
from translate import STAGES,translate
from edge import compile_edge, MODULE as EDGE
import sys
sys.path.insert(0,str(ROOT/'native'))
from edge_oracle import digests,uniform_digests

def reference(tmp,include,plugin=None):
    profile=translate(ROOT/'X5Devices.m',tmp)
    compile_relay(tmp,profile)
    compile_edge(tmp,profile)
    env={k:v for k,v in os.environ.items() if not k.upper().startswith(('RADV_','MESA_','X5_','VK_','AMD_'))}
    env.update(TEMP=str(tmp),TMP=str(tmp),TMPDIR=str(tmp),XDG_CACHE_HOME=str(tmp))
    exe=tmp/'relay.exe'
    subprocess.run([env.get('CXX','clang++'),'-std=c++17','-O2','-Werror','-Wall','-Wextra',
                    '-Wno-missing-field-initializers','-I'+str(ROOT),'-I'+str(include),
                    ROOT/'native/relay_trial.cpp','-lvulkan-1','-lbcrypt','-o',exe],
                   cwd=tmp,env=env,timeout=90,check=True)
    pins={k:v[1] for k,v in STAGES.items()}
    pins.update(relay=MODULE,edge=EDGE)
    def trial(operation,compute):
        for k,pin in pins.items():
            check(digest(tmp/(k+'.spv'))==pin,'changed shader '+k)
        options=dict(env)
        if compute:options['X5_TEST_COMPUTE']='1'
        result=subprocess.run([exe]+([operation] if operation else []),cwd=tmp,env=options,capture_output=True,text=True,timeout=60)
        check(not result.returncode,result.stderr[-1000:])
        if exe.name=='plugin.exe':
            check([line for line in result.stderr.splitlines() if line.startswith('X5 NVMTL ')]==
                  [f'X5 NVMTL queue {i}' for i in range(1,7)]+['X5 NVMTL indirect 6 pool reuses 5'],
                  'indirect plugin queue accounting')
        return json.loads(result.stdout)
    records=[trial('--arguments',flag) for flag in (False,True)]
    check(records==[dict(engine=name,records=48,bytes=3326976) for name in ('graphics','compute')],
          'producer output')
    names=('graphics','compute')
    crossed=[trial('--'+name+'-first',True) for name in names]
    check(crossed==[dict(producer=name,indirect=24,bytes=3326976,grid_sha256=list(digests()))
                    for name in names],'indirect cross-queue mismatch')
    exe=tmp/'uniform.exe'
    subprocess.run([env.get('CXX','clang++'),'-std=c++17','-O2','-Werror','-Wall','-Wextra',
                    '-Wno-missing-field-initializers','-I'+str(ROOT),'-I'+str(include),
                    ROOT/'native/uniform_trial.cpp','-lvulkan-1','-lbcrypt','-o',exe],
                   cwd=tmp,env=env,timeout=90,check=True)
    uniform=[trial(None,flag) for flag in (False,True)]
    check(uniform==[dict(engine=name,indirect=6,records=48,positions=5079,bytes=3326976,
                         grid_sha256=list(uniform_digests())) for name in names],'unpatched GPU grid mismatch')
    encoded=None
    if plugin:
        from metal_queue import compile_queue
        env.pop('NVRM_FLUSH_TIMEOUT_MS',None)
        obj=compile_queue(plugin,include,tmp,env,['-DX5_UNIFORM_QUEUE'])
        exe=tmp/'plugin.exe'
        subprocess.run([env.get('CXX','clang++'),'-std=c++17','-O2','-Werror','-Wall','-Wextra',
                        '-Wno-missing-field-initializers','-I'+str(ROOT),'-I'+str(include),
                        '-DX5_PLUGIN_QUEUE','-pthread',obj,ROOT/'native/uniform_trial.cpp','-lvulkan-1','-lbcrypt','-o',exe],
                       cwd=tmp,env=env,timeout=90,check=True)
        encoded=[trial(None,flag) for flag in (False,True)]
        check(encoded==uniform,'plugin indirect result')
    return dict(uniform=uniform,plugin=encoded,backend='Windows AMD Vulkan',macos_executed=False,module=MODULE,producer=records,crossed=crossed)

if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--run-vulkan',required=True,action='store_true')
    parser.add_argument('include',type=Path)
    parser.add_argument('--plugin-base',type=Path)
    args=parser.parse_args()
    check(os.name=='nt','Windows only')
    build=ROOT/'build';build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build) as d:
        print(json.dumps(reference(Path(d),args.include.resolve(),args.plugin_base.resolve() if args.plugin_base else None)))
