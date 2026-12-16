"""Compile the actual patched C scheduler client with only memory-backed IOKit stand-ins."""
from pathlib import Path
import os,sys,subprocess,shutil,tempfile,json
from replay import prepare,patch_data,digest,HERE,ROOT,check
from pins import images

def stage_mes(base,tmp):
    for file,pin in json.loads((HERE/'mes_inputs.json').read_text()).items():
        data=(base/'tools/phxctl'/file).read_bytes().replace(b'\r\n',b'\n')
        check(digest(data)==pin,'unexpected '+file)
        (tmp/file).write_bytes(data)
    src=base/'tools/phxctl/mesboot.c'
    (tmp/src.name).write_bytes(patch_data('mes',src.name,src.read_bytes()))
def compile_mes(base,tmp,env,flags):
    target=tmp/'IOKit';target.mkdir()
    shutil.copyfile(HERE/'mes_iokit.h',target/'IOKitLib.h')
    shutil.copyfile(HERE/'registry_fixture.h',target/'registry_fixture.h')
    stage_mes(base,tmp)
    src=tmp/'mesboot.c'
    obj=tmp/'mes.o'
    subprocess.run([env.get('CC','clang'),'-std=gnu11','-O1','-Wall','-Wextra','-Werror',
                    '-Dmain=x5_mes_entry','-DX5_PAIRED_MES','-Wno-unused-function','-I'+str(tmp),'-I'+str(ROOT),*flags,'-c',src.name,'-o',obj],
                   cwd=tmp,env=env,check=True,timeout=60)
    return obj

def exercise(base,archive):
    build=ROOT/'build';build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build) as name:
        tmp=Path(name)
        prepare(base,tmp)
        env=dict(os.environ,TMPDIR=name,TEMP=name,TMP=name,ASAN_OPTIONS='detect_leaks=0',UBSAN_OPTIONS='halt_on_error=1',
                 PTE_SYS='1',NO_CSB='1',FAULT_DEFAULT='1',VM8='1',MESBOOT_MC='0')
        flags=['-fsanitize=address,undefined','-fno-sanitize-recover=all'] if os.getenv('X5_SANITIZE')=='1' else []
        obj=compile_mes(base,tmp,env,flags)
        exe=tmp/('mes.exe' if os.name=='nt' else 'mes')
        subprocess.run([env.get('CXX','clang++'),'-std=c++17','-O1','-Wall','-Wextra','-Werror','-I'+name,
                        '-I'+str(ROOT),'-I'+str(tmp/'src'),'-I'+str(tmp/'src/phxbringup'),*flags,
                        HERE/'mes_replay.cpp',obj,'-o',exe],cwd=tmp,env=env,check=True,timeout=90)
        payload=b''.join(data for _,_,data in images(archive))
        trial=subprocess.run([exe],input=payload,env=env,cwd=tmp,timeout=60,check=True,stdout=subprocess.PIPE)
        lines=[line for line in trial.stdout.splitlines() if line.strip()]
        check(len(lines)==2 and lines[1].startswith(b"MES verified "),'unexpected scheduler stdout')
        rows=[json.loads(lines[0])]
        check(rows==[dict(mode="scheduler",service=1001,parent=1004,epoch=1,queues=3,packets=4,cursor=512,table_reads=264,
                          uploads=367,upload_words=77469)],("scheduler receipt",rows))
        print(trial.stdout.decode("utf8","replace").strip())
        wake=subprocess.run([exe,'--wake'],input=payload,env=env,cwd=tmp,timeout=60,stdout=subprocess.PIPE,check=True)
        lines=wake.stdout.splitlines()
        check(len(lines)==5 and lines[4].startswith(b'Four firmware and scheduler generations'),"wake receipt count")
        for epoch,line in enumerate(lines[:4],1):
            check(json.loads(line)==dict(rows[0],epoch=epoch),("wake scheduler receipt",line))
        print(lines[4].decode())
        for index,mask in enumerate((1,2,3,0,0,1,2),1):
            trial=subprocess.run([exe,"--drain",str(index)],input=payload,env=env,cwd=tmp,timeout=60,
                                 stdout=subprocess.PIPE,check=True)
            lines=trial.stdout.decode().splitlines()
            check(len(lines)==2 and json.loads(lines[0])==rows[0] and
                  lines[1]==f"Queue drain {index} pending {mask} online {int(not mask)}",("drain",index,lines))
        print("Seven paired queue drains after live method replay, hardware=false")
        for case in range(1,102):
            run=subprocess.run([exe,str(case)],input=payload,env=env,cwd=tmp,timeout=60,
                               stdout=subprocess.PIPE,stderr=subprocess.STDOUT)
            check(run.returncode==0 and b'MES failure contained' in run.stdout and b'"scheduler"' not in run.stdout and
                  b'AddressSanitizer' not in run.stdout and b'runtime error:' not in run.stdout,
                  (case,run.returncode,run.stdout[-700:]))
        print("Isolated MES startup fault cases passed",case)
if __name__=='__main__':exercise(*(Path(a).resolve() for a in sys.argv[1:]))
