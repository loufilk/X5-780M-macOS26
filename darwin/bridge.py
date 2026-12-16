"""Feed actual RADV request bytes into the host-compiled kernel methods. Windows test only."""
from pathlib import Path
import json,os,re,shutil,subprocess,sys,tempfile
from source import check,digest
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT/'native'))
from replay import prepare
from pins import images
from mes_replay import compile_mes
from metal_queue import compile_queue

def bridge(work,include,base,archive,views=False,model=False,edges=False,relay=False):
    views=views or model
    dll=work/'b/src/amd/vulkan/vulkan_radeon.dll'
    check(os.name=='nt' and dll.resolve().is_relative_to(work) and digest(dll)==(work/'mock.sha256').read_text().strip(),
          'use the locally built Windows mock')
    with tempfile.TemporaryDirectory(dir=work) as name:
        tmp=Path(name)
        prepare(base,tmp)
        payload=b''.join(data for _,_,data in images(archive))
        env={k:v for k,v in os.environ.items() if not k.upper().startswith(('RADV_','MESA_','X5_','VK_','AMD_'))}
        env.update(TEMP=name,TMP=name,TMPDIR=name,MESA_SHADER_CACHE_DISABLE='true',MESA_SHADER_CACHE_DIR=name,
                   XDG_CACHE_HOME=name,RADV_DARWIN_MOCK='1',RADV_DARWIN_MOCK_PROFILE='x5-test',
                   X5_MOCK_REPLAY='1',ASAN_OPTIONS='detect_leaks=0',UBSAN_OPTIONS='halt_on_error=1')
        flags=['-O1','-std=c++17','-Wall','-Wextra','-Werror','-Wno-missing-field-initializers',
               '-I'+str(include),'-I'+name,'-I'+str(ROOT),'-I'+str(tmp/'src'),'-I'+str(tmp/'src/phxbringup')]
        if os.getenv('X5_SANITIZE')=='1':flags+=['-fsanitize=address,undefined','-fno-sanitize-recover=all']
        obj=compile_mes(base,tmp,env,[f for f in flags if f.startswith(('-fsanitize','-fno-sanitize'))])
        def build(src,extra=(),objects=()):
            exe=tmp/(src.stem+'.exe')
            subprocess.run(['clang++',*flags,*extra,'-municode',src,ROOT/'native/bridge.cpp',obj,*objects,'-pthread','-o',exe],
                           env=env,cwd=tmp,check=True,timeout=120)
            return exe
        def case(exe,options,gfx,compute,expected):
            result=subprocess.run([exe,dll,Path(shutil.which('clang++')).resolve().parent],env={**env,**options},
                                  cwd=tmp,input=payload,timeout=60,stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
            log=result.stdout.decode('utf8','replace')
            check(result.returncode==0 and expected in log and 'in-process mock kext (no GPU)' in log and
                  'AddressSanitizer' not in log and 'runtime error:' not in log,log[-1600:])
            check(log.count('X5 verified firmware 439 calls 1620896 bytes 20 PSP completions')==1,
                  'missing or repeated firmware transaction')
            events=[list(map(int,m)) for m in re.findall(r'X5 replay submit (\d+) engine (\d+) ibs (\d+) fence (\d+)',log)]
            check([e[0] for e in events]==list(range(1,gfx+compute+1)),'noncontiguous submission')
            check(sum(e[1] for e in events)==compute and all(1<=e[2]<=64 for e in events),'unexpected route')
            waits=[list(map(int,m)) for m in re.findall(r'X5 replay waited (\d+) of (\d+)',log)]
            check(waits and all(t<=e<=gfx+compute for t,e in waits),'wait did not reach the replay')
            check(all(e[3]==1 for e in events),'user fence not attached')
            if exe.stem=='queue':
                words=(gfx+compute)*8192
                check(f'Queue rounds {(gfx+compute)//2} timeline {gfx+compute} words {words}' in log and
                      ('target regions remained untouched' in log)!=model and
                      ('CPU model only' in log)==model and 'Windows hardware' not in log,'queue result mismatch')
            if model:
                check(re.findall(r'X5 rejected transfer variants (\d+)',log)==['1701','533' if compute else '1525'],
                      'missing transfer fault coverage')
            if views:
                check(re.findall(r'X5 pinned grids (\d+)',log)==['2','1']*((gfx+compute)//2),
                      'command and program coverage')
            if exe.stem=='relay_trial':
                results=[tuple(map(int,m)) for m in re.findall(r'X5 relay bindings (\d+) rejected (\d+)',log)]
                check([n for n,_ in results]==[1,8,1,8,1,1,1,1,1,2,1,4],'unverified relay bindings')
                order=[1,0] if 'X5_RELAY_REVERSE' in options else [0,1]
                per_launch=32 if order[0] else 30
                check(all(f==(6+per_launch*n if i%2 else 30) for i,(n,f) in enumerate(results)),
                      'indirect PM4 and shader mutation coverage')
                check([e[1] for e in events]==order*6 and all(e[2]==2 for e in events),'producer/consumer order')
                check(all(any(t==n and end==n for t,end in waits) for n in range(2,13,2)),'missing consumer completion')
                check('"untouched":true' in log and '"hardware":false' in log,'relay fixture must not execute')
            if exe.stem=='edge_trial':
                faults=[int(v) for v in re.findall(r'X5 edge rejected (\d+)',log)]
                check(faults==[528,288,28,140,216,336],'edge fault coverage')
                check(re.findall(r'X5 edge program bindings (\d+)',log)==['8','8','1','1','2','4'],'edge ACO bindings')
                observed=re.findall(r'X5 edge decoded (\d+) launches (\d+) positions',log)
                check([(int(n),int(p)) for n,p in observed]==[(27,4743),(12,2093),(1,3),(8,864),(12,918),(18,1020)],
                      'unexpected edge PM4 coverage')
                extent=[int(v) for v in re.findall(r'X5 checked edge IB (\d+) bytes',log)]
                check(extent==[3264,1984,288,864,1312,2048],'unexpected edge command list')
                calls=list(map(int,re.findall(r'X5 NVMTL queue (\d+)',log)))
                check(calls==list(range(1,7)) and gfx+compute==6 and not (gfx and compute),'edge queue route')
                check('"untouched":true' in log and '"hardware":false' in log,'edge fixture must not execute')
            if exe.stem=='gpu26':
                pools=re.findall(r'X5 NVMTL pools (\d+) reused (\d+) drained (\d+)',log)
                check(re.findall(r'X5 NVMTL clipped (\d+)',log)==['16'],'plugin scissor routing')
                check(re.findall(r'X5 NVMTL draws (\d+)',log)==['16'],'plugin draw routing')
                check(re.findall(r'X5 NVMTL readbacks (\d+)',log)==['32'],'plugin readback routing')
                check(re.findall(r'X5 NVMTL transfers (\d+)',log)==['32'],'plugin upload routing')
                check(re.findall(r'X5 NVMTL dispatches (\d+)',log)==['3'],'plugin compute routing')
                check(pools==[('35','33','2') if compute else ('35','34','1')],'command pool lifetime')
                client=[int(x) for x in re.findall(r'X5 NVMTL queue (\d+)',log)]
                check(client==list(range(1,36)),'missing plugin submissions')
            startup=re.findall(r'X5 kernel startup (\d+) dwords (\d+) uploads (\d+) registers',log)
            check(len(startup)==1,'missing or duplicated kernel startup')
            words,bursts,regs=map(int,startup[0])
            check(words==77724 and bursts==367 and 0<regs<1000,'unexpected initialization volume')
            walk=re.findall(r'X5 page walk (\d+) maps (\d+) unmaps (\d+) IB pages',log)
            check(len(walk)==1,'missing page-table teardown')
            maps,unmaps,pages=map(int,walk[0])
            check(maps and maps==unmaps and pages>=sum(e[2] for e in events),'incomplete address validation')
            inspected={}
            if exe.stem=='relay_trial':
                inspected=dict(bindings=sum(n for n,_ in results),rejected=sum(f for _,f in results))
            return dict(**inspected,graphics=gfx,compute=compute,waits=len(waits),maps=maps,pages=pages,writes=bursts+regs,ibs=sum(e[2] for e in events),user_fences=sum(e[3] for e in events))
        if views:
            env.update(X5_TRANSFER_VIEWS='1')
        inspect=['-DX5_TRANSFER_INSPECT','-lbcrypt'] if views else []
        if model:inspect+=['-DX5_TRANSFER_MODEL']
        if relay:
            check(not views and not edges,'choose a single bridge case')
            from shaderpack import pack
            proof=pack(tmp,True)
            env['X5_TRANSFER_VIEWS']='1'
            shader=build(ROOT/'native/relay_trial.cpp',['-DX5_DIRECT','-DX5_MOCK',
                         '-DX5_TRANSFER_INSPECT','-DX5_RELAY_INSPECT','-lbcrypt'])
            expected='"relays":6,"indirect":24'
            forward=case(shader,{'X5_TEST_COMPUTE':'1'},6,6,expected)
            reverse=case(shader,{'X5_TEST_COMPUTE':'1','X5_RELAY_REVERSE':'1'},6,6,expected)
            return dict(hardware=False,untouched=True,edge=proof['edge'],relay=proof['relay'],
                        submits=24,indirect=48,bindings=forward['bindings']+reverse['bindings'],
                        rejected=forward['rejected']+reverse['rejected'],results=dict(graphics=forward,compute=reverse))
        if edges:
            check(not views,'choose a single bridge case')
            env['X5_TRANSFER_VIEWS']='1'
            from shaderpack import pack
            proof=pack(tmp,True)
            plugin=compile_queue(base,include,tmp,env,['-DX5_EDGE_QUEUE',*[f for f in flags if f.startswith(('-fsanitize','-fno-sanitize'))]])
            shader=build(ROOT/'native/edge_trial.cpp',['-DX5_DIRECT','-DX5_MOCK','-DX5_PLUGIN_QUEUE',
                         '-DX5_TRANSFER_INSPECT','-DX5_EDGE_INSPECT','-lbcrypt'],[plugin])
            expected='"grids":6,"variants":24,"dispatches":78'
            common=case(shader,{},6,0,expected)
            dedicated=case(shader,{'X5_TEST_COMPUTE':'1'},0,6,expected)
            return dict(hardware=False,untouched=True,edge=proof['edge'],submits=12,
                        dispatches=156,positions=19282,programs=21,bindings=48,rejected=3072,results=dict(common=common,dedicated=dedicated))
        queue=build(ROOT/'native/queue.cpp',inspect)
        untouched='target regions remained untouched'
        def marker(rounds):
            return f'CPU model only. Readback {rounds*16384} words. hardware=false' if model else untouched
        result={'single':case(queue,{},2,0,marker(1)),
                'dual':case(queue,{'X5_TEST_SOAK':'1'},129,129,marker(129))}
        if views:
            submits=sum(x['user_fences'] for x in result.values())
            return dict(hardware=False,programs=2,grids=3*submits//2,rejected=5460 if model else 0,modeled_words=8192*submits if model else 0,results=result)
        from shaderpack import pack
        pack(tmp)
        plugin=compile_queue(base,include,tmp,env,[f for f in flags if f.startswith(('-fsanitize','-fno-sanitize'))])
        shader=build(ROOT/'gpu26.cpp',['-DX5_DIRECT','-DX5_MOCK','-DX5_PLUGIN_QUEUE'],[plugin])
        result['render']=case(shader,{},35,0,'"untouched":true')
        result['dedicated']=case(shader,{'X5_TEST_COMPUTE':'1'},32,3,'"untouched":true')
        return dict(hardware=False,plugin_submits=70,
                plugin_pools=dict(allocated_buffers=70,pool_reuses=67,pools_destroyed=3),transport='RADV to replayed client and queues',results=result)
if __name__=='__main__':
    check(len(sys.argv)>=5 and sys.argv[5:] in ([],['--views'],['--model'],['--edges'],['--relay']),'invalid bridge arguments')
    print(json.dumps(bridge(*(Path(x).resolve() for x in sys.argv[1:5]),
                            views=sys.argv[5:]==['--views'],model=sys.argv[5:]==['--model'],edges=sys.argv[5:]==['--edges'],relay=sys.argv[5:]==['--relay'])))
