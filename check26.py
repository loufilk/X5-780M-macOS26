"""Cross-check an offline build without running, installing or signing its binaries."""
from pathlib import Path
import argparse,hashlib,json,struct,sys
ROOT=Path(__file__).resolve().parent
sys.path[:0]=[str(ROOT/'darwin'),str(ROOT/'native')]
from icd import EXPORTS
from pair import inspect_runtime, LIBRARY
from collect import FILES, dependencies, runtime_hashes
from results import decode, load
def need(ok,why):
    if not ok:raise ValueError(why)
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def match_report(record,observed):
    need(set(observed)=={'driver','plugin','probe','queue','render','startup'},'incomplete runtime')
    for role,value in observed.items():
        claimed=record[role]
        need(json.dumps(claimed,sort_keys=True)==json.dumps(value,sort_keys=True),'runtime drift '+role)
    from air import AIR
    from edge import MODULE,SOURCE
    from relay import MODULE as RMODULE,SOURCE as RSOURCE
    from translate import STAGES
    trans=record['translation']
    need(trans.get('table')=='6bef9f327d3422d7d1ea3d1a7ad96727554b2e3835ca0a07c939694ed747b6c3' and
         all(trans.get('air' if name=='probe' else name+'_air')==pin for name,pin in AIR.items()) and
         trans.get('relay')==RMODULE and trans.get('relay_source')==RSOURCE and
         trans.get('edge')==MODULE and trans.get('edge_source')==SOURCE and
         all(trans.get(key)==pin for key,(_,pin) in STAGES.items()),'unexpected shader table')
    need(record['msl']['library']==LIBRARY,'unexpected metallib')
    for key in ('compiler','source','library'):
        need(record['msl'][key]==record['translation'][key],'MSL and translated inputs disagree')
    need(len(observed['startup'])==4 and len(EXPORTS)==observed['driver']['exports'],'unexpected driver ABI')

def verify_runtime(runtime,record):
    runtime=runtime.resolve(strict=True)
    # Verify the full file set and the actual Mach-O metadata, even when the count is plausible.
    runtime_hashes(runtime,record)
    observed=inspect_runtime(runtime)
    match_report(record,observed)
    return dict(files=len(FILES)+len(dependencies(record)),exports=observed['driver']['exports'],
                driver=observed['driver']['sha256'],startup=sorted(observed['startup']),
                plugin=observed['plugin']['sha256'],macOS_executed=False)

def runtime_only(folder):
    need(folder.is_dir() and not folder.is_symlink(),'expected a local assembled pair')
    return verify_runtime(folder,decode(load(folder/'pair.json')))

def full_runtime(b,u):
    support=u['runtime']
    resources=dict(archive=u['archive'],translator=support[FILES['translator']],lookups=u['translator_queries'])
    record=dict(u['pair'],resources=resources,msl=u['msl'],translation=u['render']['translation'])
    expected=dependencies(record)
    expected.update({FILES['translator']:resources['translator'],FILES['driver']:record['driver']['sha256'],
                     FILES['metallib']:record['msl']['library']})
    need(support==expected,'runtime inventory')
    need(sha(b/'mesboot')==record['startup']['X5Mes']['sha256'],'unpaired MES tool')
    verify_runtime(b/'Runtime',record)

def verify(b,r):
    need(r['userland']['metal_warnings']=={},'Metal warnings')
    sel=r['userland']['selectors']
    need(sel['duplicates']==0 and sel['bridges']>=45 and sel['methods']>=sel['bridges']*2,'Metal selector coverage')
    radv=r['userland']['source_radv']
    need(type(radv['exports']) is int and radv['exports']==len(EXPORTS) and
         radv['strong_dynamic']==0 and radv['pages']>0,'native RADV ABI')
    paired=r['userland']['pair']
    need(radv==paired['driver'] and paired['probe']['sha256']==r['userland']['devices']['sha256'] and
         paired['plugin']['sha256']==r['userland']['metal']['sha256'],'paired component identity')
    render=r['userland']['render']
    need(all(render[k]==v for k,v in r['userland']['pair']['render'].items()) and
         render['icd']==radv['sha256'] and render['translation']['library']==r['userland']['msl']['library'] and
         render['translation']['table']=='6bef9f327d3422d7d1ea3d1a7ad96727554b2e3835ca0a07c939694ed747b6c3','embedded render probe')
    q=r['userland']['queue']
    need(q==r['userland']['pair']['queue'] and q['icd']==radv['sha256'] and q['pages']>0,'RADV queue pair')
    for key,label in [('libvulkan_radeon.dylib','sha256'),('radeon_icd.json','manifest')]:
        need(sha(b/'Runtime/nvmtl'/key)==radv[label]==r['userland']['runtime']['nvmtl/'+key],'native RADV integrity')
    c=r['compatibility']
    need(c['build']=='25G83' and c['version']=='26.6.2','unexpected kernel')
    modules={'PhxBringup','PhxAccel','WujieSleepPolicy','WujieXhciIntx'}
    need(modules==set(c['modules'])==set(r['kexts']),'module set')
    counts={};dependencies=0
    for name in sorted(modules):
        m=c['modules'][name];k=r['kexts'][name]
        image=b/'Development'/(name+'.kext')/'Contents/MacOS'/name
        need(sha(image)==k['sha256'] and k['tamper_tests']==3 and k['adhoc_pages']['sha256']>0,name+' integrity')
        lst=b/(name+'-imports.txt')
        need(sha(lst)==k['import_list_sha256'],'import manifest')
        imports=lst.read_text().splitlines()
        rows=(b/(name+'-resolved.tsv')).read_text().splitlines()
        need(rows[0]=='symbol\tprovider','resolution header')
        answers=[row.split('\t') for row in rows[1:]]
        need(len(answers)==len(set(imports))==len(imports)==k['imports']==m['linked'],'resolution count')
        need([sym for sym,provider in answers]==imports,'wrong resolution order')
        for sym,provider in answers:
            need(sym and (provider in m['dependencies'] or (provider=='com.apple.kernel' and
                 any(dep.startswith('com.apple.kpi.') for dep in m['dependencies']))),'resolution mismatch')
        counts[name]=len(imports)
        dependencies+=len(m['dependencies'])
    paths={'metal':('NVMTLDriver.bundle/Contents/MacOS/NVMTLDriver',8),'video':('libX5Video.dylib',6),
        'movie':('X5Movie',2),'power':('X5Power',2),'devices':('X5Devices',2),'queue':('X5Queue',2),'render':('X5Render',2)}
    for kind,(rel,typ) in paths.items():
        file=b/'Runtime'/rel
        need(sha(file)==r['userland'][kind]['sha256'],kind+' digest')
        a,cpu,_,t=struct.unpack_from('<4I',file.read_bytes())
        need((a,cpu,t)==(0xfeedfacf,0x1000007,typ),kind+' format')
    for name in ('mesboot','vcnboot','vcndecode','X5Panel'):
        need(sha(b/name)==r['tools'][name]['sha256'],name+' digest')
    for file,digest in r['objects'].items():need(sha(b/'obj'/file)==digest,'object drift')
    need(len(r['objects'])==11 and len(set(r['patches']))==len(r['patches'])>=16 and not r['userland']['translator_missing'],'incomplete inputs')
    need(r['firmware']==dict(files=9,payloads=17,truncations_rejected=8,simulated_rollbacks=20,device_writes=0),'firmware')
    need(r['providers']['thin_x86_64']==7 and r['acpi']['bad_ec']=='zero / all ones rejected','devices')
    need('host checks passed' in r['policy'] and '912 callbacks' in r['r3'],'missing host tests')
    need((b/'r3-tests.log').read_text().count('cancellation OK')==3,'cancellation')
    need([r['video']['cli'][t]['frames_simulated'] for t in ('h264','main','main10')]==[360,48,48],'video')
    asan=(b/'asan-combined.log').read_text()
    need(asan.count("cancellation OK")==3 and "912 callbacks" in asan and "boundary=" in asan and
         "ERROR: AddressSanitizer" not in asan,"combined ASan")
    isolated=json.loads((b/'isolated.json').read_text())
    need([t['stream'] for t in isolated]==[1,2,3] and all(t['passed'] and not t['exit'] for t in isolated),'isolated regressions')
    return {'selectors':sel,'combined_asan_passes':1,'isolated_asan_passes':3,'build':c['build'],'imports':counts,'resolved':sum(counts.values()),'dependencies':dependencies,
        'objects':len(r['objects']),'tamper_checks':12,'metal_warnings':sum(r['userland']['metal_warnings'].values()),
        'simulated_callbacks':912,'actual_macOS_execution':False}
def main(b):
    r=json.loads((b/'result.json').read_text())
    full_runtime(b,r['userland'])
    summary=verify(b,r)
    for section,name,key,value in (('userland','source_radv','exports',len(EXPORTS)-1),('userland','selectors','duplicates',1),('kexts','PhxAccel','sha256',''),('userland','movie','sha256',''),
                                    ('tools','vcnboot','sha256',''),('kexts','PhxBringup','imports',0)):
        m=r[section][name]
        was=m[key];m[key]=value
        try:verify(b,r)
        except ValueError:pass
        else:raise ValueError('negative control failed')
        m[key]=was
    summary['negative_manifest_checks']=6
    return summary
if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--pair',action='store_true',help='inspect an assembled pair and its local dependencies only')
    parser.add_argument('folder',type=Path)
    args=parser.parse_args()
    print(json.dumps((runtime_only if args.pair else main)(args.folder),indent=2))
