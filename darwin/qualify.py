"""Qualify trusted local builds on Windows. Never loads Darwin code or an installed kext.
The translator reads the GPU profile. Only --run-vulkan submits physical reference work.
"""
import argparse,json,os,subprocess,sys,tempfile
from pathlib import Path
from source import check,digest
ROOT=Path(__file__).resolve().parents[1]

def qualify(base,archive,include,darwin,fixture,runtime,hardware=False):
    check(os.name=='nt','requires Windows and the pinned translation tools')
    build=ROOT/'build';build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build) as tmp:
        env=dict(os.environ,TEMP=tmp,TMP=tmp,TMPDIR=tmp,PYTHONDONTWRITEBYTECODE='1',
                 X5_VULKAN_INCLUDE=str(include),X5_SANITIZE='1',UBSAN_OPTIONS='halt_on_error=1')
        env.pop('PYTHONPATH',None)
        completed=[]
        def run(name,args=(),markers=(),structured=False):
            print('Checking',name,file=sys.stderr,flush=True)
            result=subprocess.run([sys.executable,'-B',ROOT/(name+'.py'),*args],env=env,cwd=ROOT,
                                  timeout=300,capture_output=True,text=True,encoding='utf8',errors='replace')
            log=result.stdout+'\n'+result.stderr
            check(not result.returncode and all(m in log for m in markers) and
                  not any(x in log for x in ('ERROR: AddressSanitizer','runtime error:','UndefinedBehaviorSanitizer:')),
                  (name,log[-2000:]))
            completed.append(name)
            if structured:return json.loads(result.stdout.strip().splitlines()[-1])
        run('darwin/transport_lock',[darwin,fixture],['2 swaps and 12 wrong symbol classes'])
        run('native/test',markers=['X5 host checks passed','14 cache transactions','8224 threadgroup length','Six 3D reference grids','7680 bit changes','5079 uniform positions','256 competing cache writes','65536 Metal plane byte faults rejected','352 corruptions rejected','131072 PCI command and 23 BAR layout','704 device binding bit flips','Three stable checkpoints','432 Metal compute argument boundaries','6561 scissor bounds','1836 volume copy shapes','28224 compressed block rectangles','12870 complete slice layouts'])
        run('darwin/relay',markers=['d5d585f4a21604cf'])
        edge=run('darwin/shaderpack',structured=True)
        check(edge['rejected']==15 and len(edge['proof']['edge'])==64,'offline edge compilation')
        run('native/icb_replay',[base],['540 indirect dispatch shapes','32 indirect memory slots'])
        run('native/firmware',[archive],['60 failures blocked'])
        run('native/startup',[archive,base],['36 negative','909 faults','1789 firmware stops matched, 7156 context mismatches rejected'])
        run('native/startup_replay',[base,archive],['439 calls','16 rejected external calls','7 refused TMR sizes','20 bound PSP rejections and 20 missing fences','20 relocated aperture completions refused'])
        run('native/registry_replay',markers=['21 single close','15 typed PSP status checks','15 typed TMR size checks','Eight connection, identity','299 corrupt or ambiguous states'])
        run('native/proxy_replay',[base],['12 same-parent','512 active calls','128 closing threads'])
        run('native/surface',[base],['704 alternate bindings','Surface mark transport, 24 fault cases','4096 concurrent surface marks','1024 full-table refusals','Four expired flips held','64 foreign providers refused','Six async frames','32 concurrent presenters','17680 compositor wait decisions','4161 paired notifications'])
        run('native/pci_replay',[base],['15 runtime PCI ownership changes','PSP and page table holds','Watchdog arm serialized','Seven closed retirement states','Eleven dual-engine suspend','Five suspend deadlines','Twelve losses of the PCI window','Eighteen unstable wake snapshots','Eleven boot interruptions','22 PM transitions','48 wake interruptions','111 cold PCI window losses and 3 unstable HDP samples','2 PCI service starts, 175 rejected','balanced mappings and locks'])
        run('native/replay',[base,archive],['14 HDP changes across PSP creation','PSP, SMU and GPCOM deadlines checked at -1, 0 and +1 ns','61 hardware writes 0','Power loss after 42 command failures','CP idle, busy and pending','11 connection fields and 8 rejected binding queries','192 CP bit mutations','4 VMID bind write shadow changes','128 write shadow faults','2880 corrupt GFX preambles','Late fence polls','Eight VMIDs','42 command failures'])
        run('native/mes_replay',[base,archive],['1090 incorrect queue probe','1158 invalid or repeated','768 premature or incoherent','16920 invalid scheduler','77724 words, 367 uploads','Four firmware and scheduler generations','70 stale operations','28 stale surface marks','Seven paired queue drains','fault cases passed 101','X5 verified firmware 439 calls'])
        run('native/ring_replay',[base,archive],['260 direct submissions','1064960 dwords','all 84 dispatch','53 malformed allocations','3 descriptor faults rolled back','768 Phoenix BO releases','128 matched host prepares','13 descriptor lookups'])
        run('native/ring_replay',[base,archive,darwin/'mesa'],['260 IBs, 1064960 dwords, 923 calls','Mesa allocator and mapping lifecycle balanced','hardware=false'])
        run('native/descriptor_replay',[base,include],['642 isolated binding slots','512 storage descriptor updates','Two descriptor workspaces','256 single-view updates','Eight pool paths'])
        run('native/metal_queue',[base,include],['Metal fence clock checks passed','Metal meter validated 18 live-state cases','65536 concurrent Metal refusals','Twelve Metal allocation cases','Eighteen Metal queue outcomes','16 contested completions','4096 mixed queue attempts','1025 AIR regions, 12288 rejected field mutations','27000 threadgroup shape checks','9384 indirect argument layouts','refused and 16 encoding errors','AIR edge regions validated','Eight partial pipeline failures','4096 owned variants and cache hits','128 native transfer pairs','Three compressed slices and seven refusals','Six depth or stencil plane copies','1024 compute grids, 15127 chunks, 2 wide grids, 2 descriptor errors','Async upload lifetime checks',
                                                 'Fifteen fallback image and eleven sparse binding cases'])
        run('darwin/transport',[darwin/'mesa',base],['Eight split wait snapshots','134 checks, 0 failures','68 malformed sync batches','Submitted and completed timeline points','Five recycled sync handles','Six full CS paths','Eight dependency deadline checks','2048 threaded timeline','8192 timeline','3300 sequence',
                                                      '3089 invalid plans','25 split interruption','257 split sizes','20 malformed allocation fields',
                                                      '64 context IDs accepted','CPU cache balanced','2048 immediate BO replacements','4096 final slots','Hello refused 8','30 direct and proxy','Mesa binding pin refused'])
        run('darwin/test_pair',[runtime,darwin,base],['rejected 259','Runtime audit checked 21 files and rejected 34 metadata mutations'])
        run('native/test_results',[runtime/'pair.json'],['rejected 1099 malformed transcripts'])
        run('native/test_session',[runtime/'pair.json'],['rejected 1148 corrupt records across 18 steps'])
        run('native/test_collect',[runtime],['checked 21 runtime files and rejected 46 invalid inputs'])
        run('native/test_relay',[runtime],['27-step generated fixture','4608 relay digest bit changes'])
        run('native/test_edges',[runtime],['24-step generated fixture','Six alternate shader identities','4608 altered digest bits'])
        run('native/test_observation',[runtime],['20-step fixtures only, rejected 172','21-step fixtures only, rejected 145'])
        run('darwin/test_icd',[darwin],['rejected 15'])
        run('darwin/test_air',markers=['rejected 16','six stage swaps'])
        pair=json.loads((runtime/'pair.json').read_text())
        tools=run('darwin/metal_tools',structured=True)
        check(tools['compilations']==3 and tools['air']==pair['translation']['air'] and
              tools['metallib']==pair['msl']['library']==pair['translation']['library'] and
              tools['source']==pair['translation']['source'],'compiler or library mismatch')
        driver=pair['driver']
        check(driver['exports']==23 and driver['strong_dynamic']==0 and
              driver['sha256']==digest(darwin/'b/src/amd/vulkan/libvulkan_radeon.dylib')==
              digest(runtime/'nvmtl/libvulkan_radeon.dylib'),'Darwin artifact mismatch')
        vk=run('darwin/fixture',[fixture,include],structured=True)
        shader=run('darwin/shader_trial',[fixture,include],structured=True)
        isa=shader['isa']
        check(isa['target']=='gfx1103' and not isa['executed'] and isa['matched_pipeline_records']==7 and
              isa['compiler_records']==12 and isa['mutations_rejected']==117 and isa['pipeline_bytes']==1404 and isa['pipeline_instructions']==261,'shader binary coverage')
        transfer=run('darwin/transfer_isa',[fixture,include],structured=True)
        check(transfer['profiles']==2 and transfer['rejected']==92 and not transfer['hardware'],'meta shader lock')
        model=run('darwin/bridge',[fixture,include,base,archive,'--model'],structured=True)
        check(not model['hardware'] and model['modeled_words']==2129920 and model['grids']==390
              and model['rejected']==5460,'transfer model')
        bridge=run('darwin/bridge',[fixture,include,base,archive],structured=True)
        check(all(model['results'][mode]==bridge['results'][mode] for mode in ('single','dual')),
              'transfer path changed submission counts')
        check(len(vk['passed'])==13 and not vk['hardware'] and not bridge['hardware'] and
              bridge['plugin_submits']==70 and len(shader['aco'])>=7,'fixture coverage')
        check(bridge['plugin_pools']==dict(allocated_buffers=70,pool_reuses=67,pools_destroyed=3),'pool coverage')
        routes=bridge['results']
        totals={k:sum(entry[k] for entry in routes.values()) for k in
                ('graphics','compute','ibs','user_fences','waits','maps','pages')}
        check(totals['graphics']+totals['compute']==totals['user_fences']==330 and
              totals['ibs']==660 and totals['waits']>=4 and totals['pages']>=660 and
              all(entry['writes']==622 for entry in routes.values()),'unexpected bridge coverage')
        check(all(pair['translation'][key]==shader['translation'][key] for key in ('source','vert','frag','comp')),
              'fixture shader identity')
        grids=run('darwin/bridge',[fixture,include,base,archive,'--edges'],structured=True)
        check(not grids['hardware'] and grids['untouched'] and
              grids['edge']==edge['proof']['edge']==pair['translation']['edge'] and
              edge['proof']['table']==pair['translation']['table'] and
              edge['proof']['edge_source']==pair['translation']['edge_source'] and
              grids['submits']==12 and grids['dispatches']==156 and grids['programs']==21 and
              grids['bindings']==48 and grids['positions']==19282 and grids['rejected']==3072,'edge bridge')
        for route,commands in [('common',(6,0)),('dedicated',(0,6))]:
            row=grids['results'][route]
            check((row['graphics'],row['compute'])==commands and row['user_fences']==6 and row['ibs']==12 and
                  row['waits']>=6 and row['pages']>=12 and row['writes']==622,'edge coverage '+route)
        relay=run('darwin/bridge',[fixture,include,base,archive,'--relay'],structured=True)
        check(not relay['hardware'] and relay['untouched'] and relay['edge']==grids['edge'] and
              relay['relay']==edge['proof']['relay']==pair['translation']['relay'] and
              edge['proof']['relay_source']==pair['translation']['relay_source'] and
              relay['submits']==24 and relay['indirect']==48 and
              relay['bindings']==60 and relay['rejected']==1920,'indirect relay identity')
        for direction in ('graphics','compute'):
            row=relay['results'][direction]
            check(row['graphics']==row['compute']==6 and row['user_fences']==12 and row['ibs']==24 and
                  row['waits']>=6 and row['pages']>=24 and row['writes']==622,'relay coverage '+direction)
        reference=None
        if hardware:
            run('darwin/reference',['--run-vulkan',include,'--plugin-base',base],['Windows NVMTL C paths matched','verified 2113536 words','Four image cases, 4437 payload bytes, 61099 unchanged bytes'])
            capture=run('darwin/air_run',['--run-vulkan','--plugin-base',base],structured=True)
            check(capture['plugin_regions']==32 and capture['plugin_submits']==70 and capture['result']==capture['dedicated'] and
                  capture['direct_control'] and all(capture['translation'][k]==pair['translation'][k]
                  for k in ('source','vert','frag','comp')),'hardware/reference mismatch')
            check(capture['plugin_pools']==bridge['plugin_pools'],'reference pool coverage')
            sys.path.insert(0,str(ROOT/'native'))
            from edge_oracle import digests,uniform_digests
            physical=run('darwin/edge_run',['--run-vulkan',include,'--plugin-base',base],structured=True)
            check(physical['spv']==grids['edge'] and not physical['macos_executed'] and
                  physical['backend']=='Windows Vulkan','edge profile')
            for name,count in [('direct',24),('plugin',78)]:
                check(physical[name]==[dict(grids=6,variants=24,dispatches=count,positions=9641,
                      bytes=3326976,dedicated=d,grid_sha256=list(digests())) for d in (False,True)],'edge readback '+name)
            crossed=run('darwin/relay_run',['--run-vulkan',include,'--plugin-base',base],structured=True)
            check(crossed['module']==relay['relay'] and not crossed['macos_executed'] and
                  crossed['backend']=='Windows AMD Vulkan' and
                  crossed['plugin']==crossed['uniform']==[dict(engine=e,indirect=6,records=48,positions=5079,bytes=3326976,
                                            grid_sha256=list(uniform_digests())) for e in ('graphics','compute')] and
                  crossed['producer']==[dict(engine=e,records=48,bytes=3326976) for e in ('graphics','compute')] and
                  crossed['crossed']==[dict(producer=e,indirect=24,bytes=3326976,grid_sha256=list(digests()))
                                       for e in ('graphics','compute')],'indirect relay readback')
            reference=dict(driver='Windows Vulkan',edges=physical,relay=crossed,planes=dict(cases=4,bytes=4437,preserved=61099,nvmtl_uploads=12,nvmtl_readbacks=12),plugin_regions=capture['plugin_regions'],plugin_pools=capture['plugin_pools'],plugin_submits=70,soak_words=2113536,per_mode=capture['result'])
        report=dict(schema=2,macos_executed=False,metal_tools=tools,isa=isa,driver=driver['sha256'],plugin=pair['plugin']['sha256'],
                    exports=driver['exports'],metal_entries=sum(pair['dispatch']['by_scope'].values()),
                    mock=dict(hardware=False,edges=grids,relay=relay,transfer=transfer,model=model,totals=totals,routes=routes,plugin_pools=bridge['plugin_pools'],plugin_submits=70,aco_records=len(shader['aco']),
                              fixture_cases=len(vk['passed'])),physical_reference=reference,completed=completed)
        import queue_totals
        mock=report['mock']
        mock['combined']=queue_totals.totals(mock)
        mock['accounting_rejections']=queue_totals.test(mock)
        return report

if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    for key in ('base','archive','include','darwin','fixture','runtime'):p.add_argument(key,type=Path)
    p.add_argument('--run-vulkan',action='store_true',help='also run Windows 780M offscreen workloads')
    args=p.parse_args()
    print(json.dumps(qualify(*(getattr(args,k).resolve() for k in
                               ('base','archive','include','darwin','fixture','runtime')),args.run_vulkan),indent=2))
