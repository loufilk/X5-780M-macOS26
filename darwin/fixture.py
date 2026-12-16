"""Test only a freshly built, trusted Windows mock fixture, never an installed ICD."""
from pathlib import Path
import json,os,subprocess,sys,tempfile,shutil
from source import check,digest
ROOT=Path(__file__).resolve().parents[1]

def fixture(work,include):
    dll=work/'b/src/amd/vulkan/vulkan_radeon.dll'
    check(os.name=='nt' and dll.is_file() and dll.resolve().is_relative_to(work),'Windows fixture only')
    check(digest(dll)==(work/'mock.sha256').read_text().strip(),'fixture binary changed')
    with tempfile.TemporaryDirectory(dir=work) as tmp:
        exe=Path(tmp)/'queue.exe'
        env={k:v for k,v in os.environ.items() if not k.upper().startswith(('RADV_','MESA_','X5_','VK_','AMD_'))}
        env.update(TEMP=tmp,TMP=tmp,TMPDIR=tmp,MESA_SHADER_CACHE_DISABLE='true',MESA_SHADER_CACHE_DIR=tmp,
                   XDG_CACHE_HOME=tmp,RADV_DARWIN_MOCK='1',RADV_DARWIN_MOCK_PROFILE='x5-test',
                   ASAN_OPTIONS='detect_leaks=0')
        flags=['-fsanitize=address,undefined','-fno-sanitize-recover=all'] if os.getenv('X5_SANITIZE')=='1' else []
        subprocess.run(['clang++','-municode','-O1','-std=c++17','-Wall','-Wextra','-Werror','-Wno-missing-field-initializers',
                        *flags,'-I'+str(include),'-I'+str(ROOT),ROOT/'native/queue.cpp','-o',exe],
                       env=env,cwd=tmp,check=True,timeout=90)
        def case(name,options,status,expected):
            p=subprocess.run([exe,dll,Path(shutil.which("clang++")).resolve().parent],env={**env,**options},cwd=tmp,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,
                             timeout=30,text=True,encoding='utf8',errors='replace')
            log=p.stdout
            check(p.returncode==status and all(t in log for t in expected) and
                  ('Fence OK' in log)==(status==0) and 'in-process mock kext (no GPU)' in log and
                  'runtime error:' not in log and 'AddressSanitizer' not in log,(name,p.returncode,log[-1600:]))
            return name
        results=[case('submit',{},0,['ABI 1.12, build 34','One graphics and one compute ring','Device OK','Resolved 108 required Metal entries','Fence OK','target regions remained untouched','Timeline 2 confirmed','2 submits, 2 seqs']),
                 case('creation failure',{'X5_TEST_FAILURE':'1'},2,['CreateDevice returned -9'])]
        for key in ('X5_BAD_ABI','X5_BAD_BOARD','X5_STALE_TOPOLOGY','RADV_DARWIN_MOCK_PROFILE'):
            results.append(case(key,{key:'unknown'},3,['Devices 0']))
        results.append(case('delayed retirement',{'RADV_DARWIN_MOCK_LAG_MS':'40'},0,
                            ['Timeline 2 confirmed','2 submits, 2 seqs']))
        results.append(case('device lost',{'RADV_DARWIN_MOCK_HANG':'1'},2,['HUNG latched',') -4']))
        results.append(case('bounded timeout',{'RADV_DARWIN_MOCK_LAG_MS':'3000'},2,
                            ['Submit OK','failed vkWaitForFences',') 2']))
        results.append(case('fresh connection',{},0,['Timeline 2 confirmed','2 submits, 2 seqs']))
        results.append(case('graphics to compute',{'X5_TEST_DUAL':'1','RADV_DARWIN_MOCK_LAG_MS':'80'},0,
                            ['Dedicated compute consumer','graphics 1 compute 1 pending switches 0','Timeline 2 confirmed']))
        results.append(case('129 dual cycles',{'X5_TEST_SOAK':'1'},0,
                            ['graphics 129 compute 129','258 submits, 258 seqs','timeline 258 words 2113536']))
        results.append(case('absent replay callback',{'X5_MOCK_REPLAY':'1'},2,
                            ['CS has been rejected','failed vkQueueSubmit',') -4']))
        return dict(transport='in-process mock',hardware=False,passed=results)
if __name__=='__main__':print(json.dumps(fixture(*[Path(x).resolve() for x in sys.argv[1:]])))
