"""Execute the real read-only inventory against typed registry fixtures."""
from pathlib import Path
import json,os,subprocess,tempfile
HERE=Path(__file__).resolve().parent
ROOT=HERE.parent

def run():
    build=ROOT/'build';build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build) as tmp:
        env=dict(os.environ,TEMP=tmp,TMP=tmp,TMPDIR=tmp,ASAN_OPTIONS='detect_leaks=0',UBSAN_OPTIONS='halt_on_error=1')
        flags=['-O1','-Wall','-Wextra','-Werror','-std=c++17','-I'+str(ROOT),'-fno-omit-frame-pointer']
        if os.getenv('X5_SANITIZE')=='1':flags+=['-fsanitize=address,undefined','-fno-sanitize-recover=all']
        exe=Path(tmp)/('registry.exe' if os.name=='nt' else 'registry')
        subprocess.run([env.get('CXX','clang++'),*flags,HERE/'registry_replay.cpp','-o',exe],env=env,cwd=tmp,
                       check=True,timeout=90)
        result=subprocess.run([exe],env=env,cwd=tmp,text=True,stdout=subprocess.PIPE,check=True,timeout=20)
        rows=[json.loads(line) for line in result.stdout.splitlines() if line.startswith('{')]
        if len(rows)!=9 or [r.get('phase') for r in rows[:4]]!=list(range(4)) or any(
            r['client_opens'] or r['selectors'] or r['linked']!=(i<4) or
            set(r)&{'phys','mc','address','serial','path'} for i,r in enumerate(rows)):
            raise ValueError('invalid inventory report')
        if result.stdout.count('21 single close and provider rediscovery cases passed')!=1:
            raise ValueError('incomplete close coverage')
        if result.stdout.count('Eight connection, identity and live layout cases')!=1:
            raise ValueError('incomplete connection coverage')
        if result.stdout.count('15 typed PSP status checks passed')!=1:
            raise ValueError('incomplete PSP registry checks')
        if result.stdout.count('15 typed TMR size checks passed')!=1:
            raise ValueError('incomplete TMR mismatch registry checks')
        print('15 typed TMR size checks passed')
        print('15 typed PSP status checks passed')
        print('Eight connection, identity and live layout cases')
        print('21 single close and provider rediscovery cases passed')
        print(result.stdout.splitlines()[-1])
if __name__=='__main__':run()
