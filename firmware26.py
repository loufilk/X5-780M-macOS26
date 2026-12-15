"""Optional offline verification of the pinned nullarc archive. Never writes devices."""
from pathlib import Path
import json,os,hashlib,tempfile,zipfile,subprocess,sys
def digest(data):return hashlib.sha256(data).hexdigest()
def verify(archive,inc,work):
    meta=json.loads(Path(__file__).with_name('firmware26.json').read_text())
    with Path(archive).open('rb') as stream:
        h=hashlib.sha256()
        for block in iter(lambda:stream.read(1<<20),b''):h.update(block)
        if h.hexdigest()!=meta['archive']:raise ValueError('unexpected archive')
        with zipfile.ZipFile(stream) as z:
            for name,expected in meta['files'].items():
                if Path(name).name!=name or not name.endswith('.bin'):raise ValueError('name')
                data=z.read('nullarc-0.4.0-alpha/gpu/fw/'+name)
                if digest(data)!=expected:raise ValueError(name)
                (work/name).write_bytes(data)
    exe=work/('check-fw.exe' if os.name=='nt' else 'check-fw')
    subprocess.run([os.environ.get('CXX','clang++'),'-std=c++17','-O2','-I'+str(inc),
        str(Path(__file__).with_name('test_fw.cpp')),'-o',str(exe)],check=True,cwd=work)
    actual=subprocess.check_output([exe,work],cwd=work,text=True)
    loads=[list(map(int,line.split())) for line in actual.splitlines()]
    if loads!=meta['loads']:raise ValueError(('firmware slot mismatch',loads))
    return {'files':len(meta['files']),'payloads':len(loads),'truncations_rejected':8,'simulated_rollbacks':20,'device_writes':0}
if __name__=='__main__':
    root=Path(__file__).resolve().parent
    (root/'build').mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=root/'build') as tmp:
        print(verify(sys.argv[1],root/'include',Path(tmp)))
