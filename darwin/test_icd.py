"""Negative checks against a finished build. Uses scratch data only."""
from pathlib import Path
import json,sys,tempfile
from pages import verify
from manifest import validate,LIB
from source import check
from stage import stage,inspect
from icd import imports
def test(work):
    tests=0
    def reject(fn,*a):
        nonlocal tests
        try:fn(*a)
        except ValueError:tests+=1
        else:raise AssertionError('negative check succeeded')
    with tempfile.TemporaryDirectory(dir=work) as tmp:
        d=Path(tmp)/'nvmtl'
        result=stage(work,d)
        check(result==inspect(d),'staging result')
        reject(stage,work,d)
        raw=(d/LIB).read_bytes()
        for i in (0,12,4096,len(raw)//2,len(raw)-64):
            b=bytearray(raw);b[i]^=1
            reject(verify,b)
        reject(verify,raw[:-1])
        reject(verify,raw+b'\0')
        p=d/'radeon_icd.json'
        src=p.read_text()
        for k,v in [('library_path','../'+LIB),('library_path','/tmp/'+LIB),('library_path',LIB),
                    ('library_arch','32'),('api_version','1.3.0')]:
            t=json.loads(src);t['ICD'][k]=v;p.write_text(json.dumps(t))
            reject(validate,d)
        reject(imports,['(undefined) external ___cpu_model (dynamically looked up)'])
        reject(imports,['(undefined) weak external _other_AB (dynamically looked up)'])
        check(tests==15,'test count')
        print('rejected',tests,'ICD mutations and invalid inputs')
if __name__=='__main__':test(Path(sys.argv[1]))
