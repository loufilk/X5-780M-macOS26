"""Run a memory-only control or a locally built combined video test, preserving every failure."""
import argparse, json, os, re, subprocess, tempfile
from pathlib import Path
def summarize(data,rc,video):
    lines=data.decode('utf-8','replace')
    fault=re.search(r'unknown address (0x[0-9a-fA-F]+)',lines)
    zone='unknown' if fault else 'none'
    if fault:
        for lo,hi,name in re.findall(r'\[(0x\w+), (0x\w+)\].*?\|\| (\w+)',lines):
            if int(lo,16)<=int(fault[1],16)<=int(hi,16):zone=name
    completed=('912 callbacks' in lines and lines.count('cancellation OK')==3) if video else 'allocation checksum' in lines
    return {'exit':rc,'completed':completed,'reported_address_range':zone,'padding_recorded':'boundary=' in lines,'ok':not rc and completed}
def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('--runs',type=int,default=3)
    ap.add_argument('--video',type=Path,nargs=4,metavar=('LOCAL_EXE','H264','HEVC','MAIN10'))
    ap.add_argument('--logs',type=Path,help='new local directory, never publish raw logs')
    a=ap.parse_args()
    if not 1<=a.runs<=100:ap.error('use 1..100 runs')
    if a.logs:a.logs.mkdir(exist_ok=False)
    root=Path(__file__).resolve().parent
    base=root/'build';base.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=base) as name:
        env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0:verbosity=1',UBSAN_OPTIONS='halt_on_error=1',
                 TMPDIR=name,TEMP=name,TMP=name)
        if a.video:cmd=[p.resolve(strict=True) for p in a.video]
        else:
            cmd=[Path(name)/('control.exe' if os.name=='nt' else 'control')]
            subprocess.run([os.environ.get('CXX','clang++'),'-std=c++17','-O1','-g','-fsanitize=address,undefined',
                '-fno-sanitize-recover=all',root/'asan_control.cpp','-o',cmd[0]],env=env,cwd=name,check=True)
        rows=[]
        for i in range(a.runs):
            cp=subprocess.run(cmd,cwd=name,env=env,stdout=subprocess.PIPE,stderr=subprocess.STDOUT,timeout=120)
            if a.logs:(a.logs/f'run-{i}.log').write_bytes(cp.stdout)
            rows.append(summarize(cp.stdout,cp.returncode,bool(a.video)))
        print(json.dumps(rows,indent=2))
        if not all(x['ok'] for x in rows):raise SystemExit(1)
if __name__=='__main__':main()
