"""Copy a verified source-built ICD into a new local directory. Never installs it."""
from pathlib import Path
import os,json,shutil,sys,tempfile
from source import check,digest
from icd import audit
from pages import verify
from manifest import LIB,manifest,validate
def inspect(directory):
    lib=validate(directory)
    report=audit(lib)
    report.update(pages=verify(lib.read_bytes()),manifest=digest(directory/'radeon_icd.json'))
    return report
def stage(work,dest):
    check(not dest.exists(),'refuse to replace an existing driver directory')
    root=work/'b/src/amd/vulkan'
    source=root/LIB
    report=json.loads((work/'icd.json').read_text())
    check(audit(source)==report,'library drift since build')
    item=manifest(root/'radeon_icd.x86_64.json')
    dest.parent.mkdir(exist_ok=True,parents=True)
    with tempfile.TemporaryDirectory(dir=dest.parent) as name:
        leaf=Path(name)/'nvmtl';leaf.mkdir()
        shutil.copyfile(source,leaf/LIB)
        (leaf/'radeon_icd.json').write_text(json.dumps(item,indent=2)+'\n',newline='\n')
        result=inspect(leaf)
        check(all(result[k]==v for k,v in report.items()),'staged copy differs')
        leaf.rename(dest)
    return result
if __name__=='__main__':print(json.dumps(stage(*(Path(x).resolve() for x in sys.argv[1:])),indent=2))
