"""Cross-check an offline build without running, installing or signing its binaries."""
from pathlib import Path
import hashlib,json,struct,sys
def need(ok,why):
    if not ok:raise ValueError(why)
def sha(p):return hashlib.sha256(p.read_bytes()).hexdigest()
def verify(b,r):
    need(r['userland']['metal_warnings']=={},'Metal warnings')
    sel=r['userland']['selectors']
    need(sel['duplicates']==0 and sel['bridges']>=45 and sel['methods']>=sel['bridges']*2,'Metal selector coverage')
    radv=r['userland']['source_radv']
    need(radv['exports']==22 and radv['strong_dynamic']==0 and radv['pages']>0,'native RADV ABI')
    render=r['userland']['render']
    need(all(render[k]==v for k,v in r['userland']['pair']['render'].items()) and
         render['icd']==radv['sha256'] and render['translation']['library']==r['userland']['msl']['library'] and
         render['translation']['table']=='3a72f0583b482e78b473cee4b24a45b575de3b2dc976e5cd8ce12aa94927f19f','embedded render probe')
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
    summary=verify(b,r)
    for section,name,key,value in (('userland','selectors','duplicates',1),('kexts','PhxAccel','sha256',''),('userland','movie','sha256',''),
                                    ('tools','vcnboot','sha256',''),('kexts','PhxBringup','imports',0)):
        m=r[section][name]
        was=m[key];m[key]=value
        try:verify(b,r)
        except ValueError:pass
        else:raise ValueError('negative control failed')
        m[key]=was
    summary['negative_manifest_checks']=5
    return summary
if __name__=='__main__':print(json.dumps(main(Path(sys.argv[1])),indent=2))
