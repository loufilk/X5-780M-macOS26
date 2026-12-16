"""Submit the pinned translated shaders to the complete Windows RADV fixture."""
from pathlib import Path
import re
import os,json,shutil,subprocess,sys,tempfile
from source import check,digest
from shaderpack import pack,ROOT

def compiler_log(text):
    # Consume compiler statistics, never publish the raw dump or pipeline keys.
    text='\n'.join(line for line in text.splitlines() if line.strip())
    records=[]
    labels={'Compute Shader':'CS','Pixel Shader':'FS','Vertex Shader as ESGS':'VS'}
    for stage,body in re.findall(r'^(Compute Shader|Pixel Shader|Vertex Shader as ESGS):\n'
                                 r'\*\*\* SHADER STATS \*\*\*\n(.*?)^\*{8,}$',text,re.M|re.S):
        fields={k:int(v) for k,v in re.findall(r'^([\w -]+): (\d+)$',body,re.M)}
        need=('SGPRs','VGPRs','Code size','Scratch size','Spilled SGPRs','Spilled VGPRs','Instructions')
        check(all(n in fields for n in need),'missing shader statistics')
        check(all(fields[n]>0 for n in ('Code size','Instructions','VGPRs')),'empty shader')
        check(not any(fields[n] for n in ('Scratch size','Spilled SGPRs','Spilled VGPRs')),'unexpected spill')
        records.append(dict(stage=labels[stage],bytes=fields['Code size'],instructions=fields['Instructions'],
                            vgprs=fields['VGPRs'],sgprs=fields['SGPRs']))
    for which,expected in [('CS',3),('VS',2),('FS',2)]:
        check(sum(rec['stage']==which for rec in records)==expected and
              text.count('ACO shader stage: SW ('+which+')')>=expected,'missing ACO stage '+which)
    return records

def submit(work,include,tmp,options=None):
    dll=work/'b/src/amd/vulkan/vulkan_radeon.dll'
    check(os.name=='nt' and dll.resolve().is_relative_to(work) and digest(dll)==(work/'mock.sha256').read_text().strip(),
          'requires the same trusted local test ICD')
    env={k:v for k,v in os.environ.items() if not k.upper().startswith(('RADV_','MESA_','X5_','VK_','AMD_'))}
    env.update(TEMP=str(tmp),TMP=str(tmp),TMPDIR=str(tmp),MESA_SHADER_CACHE_DISABLE='true',MESA_SHADER_CACHE_DIR=str(tmp),
               XDG_CACHE_HOME=str(tmp),RADV_DARWIN_MOCK='1',RADV_DARWIN_MOCK_PROFILE='x5-test',X5_TRACE_IB='1',
               ASAN_OPTIONS='detect_leaks=0')
    flags=['-fsanitize=address,undefined','-fno-sanitize-recover=all'] if os.getenv('X5_SANITIZE')=='1' else []
    exe=tmp/'shader.exe'
    subprocess.run(['clang++','-std=c++17','-O1','-Wall','-Wextra','-Werror','-Wno-missing-field-initializers',
                    *flags,'-DX5_DIRECT','-DX5_MOCK','-municode','-I'+str(include),'-I'+str(ROOT),'-I'+str(tmp),
                    ROOT/'gpu26.cpp','-o',exe],cwd=tmp,env=env,check=True,timeout=90)
    p=subprocess.run([exe,dll,Path(shutil.which('clang++')).resolve().parent],env={**env,**(options or {})},cwd=tmp,
                     timeout=40,capture_output=True,text=True,encoding='utf8',errors='replace')
    check(p.returncode==0 and 'mock client closed: 35 submits, 35 seqs' in p.stderr and
          'AddressSanitizer' not in p.stderr and 'runtime error:' not in p.stderr,p.stderr[-1600:])
    record=json.loads(p.stdout)
    check(record==dict(hardware=False,submissions=35,dispatches=3,clears=16,draws=16,untouched=True),'unexpected work')
    hits=re.findall(r'X5 mock IBs (\d+) bytes (\d+) dispatch (\d+) draw (\d+) acquire (\d+) links (\d+) unparsed (\d+)',p.stderr)
    check(len(hits)==1,'missing or duplicate IB report')
    n,size,comp,draw,acquire,links,gaps=map(int,hits[0])
    check(n>=35 and size>=n*4 and comp>=3 and draw>=16 and acquire and not gaps,'incomplete top-level packets')
    record['packets']=dict(ibs=n,bytes=size,dispatch=comp,draw=draw,acquire=acquire,links=links,unparsed=gaps)
    if options and options.get('RADV_DEBUG'):
        from isa import audit
        record['aco']=compiler_log(p.stderr)
        record['isa']=audit(p.stderr,record['aco'],tmp)
    if options and options.get('X5_TEST_COMPUTE'):
        check('graphics 32 compute 3' in p.stderr and 'Dedicated compute dispatches verified by fence' in p.stderr,
              'incorrect hardware engine selection')
        record['queues']=dict(graphics=32,compute=3)
    return record

def trial(work,include):
    with tempfile.TemporaryDirectory(dir=work) as name:
        tmp=Path(name)
        proof=pack(tmp)
        normal=submit(work,include,tmp)
        debug=submit(work,include,tmp,{'RADV_DEBUG':'shaders,shaderstats','X5_ACO_ISA':'1'})
        check(debug['packets']==normal['packets'],'debug altered packet summary')
        dedicated=submit(work,include,tmp,{'X5_TEST_COMPUTE':'1'})
        return dict(translation=proof,result=normal,aco=debug['aco'],isa=debug['isa'],dedicated=dedicated)
if __name__=='__main__':print(json.dumps(trial(*(Path(x).resolve() for x in sys.argv[1:]))))
