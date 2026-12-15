"""Materialize only patched text files into a new directory. Never executes upstream code."""
from pathlib import Path
import argparse, hashlib, json, re
HERE=Path(__file__).resolve().parent
def check(ok,why):
    if not ok:raise ValueError(why)
def digest(b):return hashlib.sha256(b).hexdigest()

def patch_data(tag,name,original):
    # Accept only this exact base and hunk positions. No fuzzy or path-based application.
    diff=(HERE/(tag+".patch")).read_bytes().replace(b"\r\n",b"\n").splitlines(True)
    src=original.replace(b"\r\n",b"\n")
    check(diff[0].strip()==b"Base-SHA256: "+digest(src).encode(),"source drift: "+name)
    check(diff[1:3]==[f"--- a/{name}\n".encode(),f"+++ b/{name}\n".encode()],"bad patch filename")
    src=src.splitlines(True)
    pos=0; out=[]; i=3
    while i<len(diff):
        h=re.fullmatch(rb"@@ -(\d+)(?:,(\d+))? \+(\d+)(?:,(\d+))? @@\n",diff[i])
        check(h is not None,"bad hunk: "+name)
        a,n,b,m=[int(v or 1) for v in h.groups()]
        check(pos<=a-1<=len(src),"out of range")
        out.extend(src[pos:a-1]); pos=a-1; i+=1
        check(b-1==len(out),"wrong hunk location")
        while i<len(diff) and not diff[i].startswith(b"@@ "):
            flag,line=diff[i][:1],diff[i][1:]; i+=1
            check(flag in (b" ",b"+",b"-"),"invalid hunk line")
            if flag!=b"+":
                check(pos<len(src) and line==src[pos],"context mismatch "+name)
                pos+=1
            if flag!=b"-": out.append(line)
        check(pos==a-1+n and len(out)==b-1+m,"hunk length mismatch")
    check(i>3,"empty patch")
    return b"".join(out+src[pos:])

def validate(base,video,local):
    paths=json.loads((HERE/'patches.json').read_text())
    check(len(paths)>=16 and set(paths)=={f.stem for f in HERE.glob('*.patch')},'unexpected patch count')
    results={}
    for tag,rel in paths.items():
        check(re.fullmatch('[a-z]+',tag) and re.fullmatch('[A-Za-z0-9_./-]+',rel) and '..' not in rel and not rel.startswith('/'),'patch path')
        root=local if tag in ('battery','touch','usb','sleep','panel') else video if rel.startswith('video/') else base
        inp=root/(rel[6:] if rel.startswith('video/') else rel)
        check(inp.resolve().is_relative_to(root.resolve()),'input path')
        data=inp.read_bytes()
        results[rel]=patch_data(tag,inp.name,data)
        try:patch_data(tag,inp.name,data+b'?')
        except ValueError as err:check('source drift' in str(err),'unexpected error')
        else:raise ValueError('changed source accepted')
    check(len(results)==len(paths),'duplicate output')
    return results

def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('base',type=Path,help='nullarc e1bbe9d0 checkout')
    ap.add_argument('video',type=Path,help='nullarc 53f79f20 checkout')
    ap.add_argument('--output',type=Path,help='new directory, omitted to check only')
    args=ap.parse_args()
    results=validate(args.base,args.video,HERE/'baseline')
    n=len(results)
    if args.output:
        args.output.mkdir(exist_ok=False)
        for p in HERE.glob('X5*'):
            if p.is_file() and p.suffix in ('.h','.hpp','.cpp','.m'):results[p.name]=p.read_bytes()
        for rel,data in results.items():
            dst=args.output/rel
            check(dst.resolve().is_relative_to(args.output.resolve()),'output path')
            dst.parent.mkdir(parents=True,exist_ok=True)
            with dst.open('xb') as f:f.write(data)
    print(f'{n}/{n} patches checked, {n}/{n} base mutations rejected')
if __name__=='__main__':main()
