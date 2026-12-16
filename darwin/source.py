"""Extract only the locked Mesa mirror tarball to a fresh directory. Python 3.11+."""
from pathlib import Path
import hashlib,subprocess,tarfile,sys
REV='f5cb8ee032adabef599ae892ec4e42d796b84da9'
URL='https://codeload.github.com/chaotic-cx/mesa-mirror/tar.gz/'+REV
SHA='5ab61958abccc76c366a57be31735e2c78320cb36a06f84ae860d91ca221c7f7'
def check(ok,why):
    if not ok:raise ValueError(why)
def digest(p):
    with p.open('rb') as f:return hashlib.file_digest(f,'sha256').hexdigest()
def normalized(p):
    return hashlib.sha256(p.read_bytes().replace(b'\r\n',b'\n')).hexdigest()
def extract(src,dst):
    check(digest(src)==SHA,'Archive changed. Verify the revision and content independently.')
    with tarfile.open(src,'r|gz') as t:
        check(t.next().pax_headers.get('comment')==REV,'PAX commit ID mismatch')
    dst.mkdir(exist_ok=False)
    subprocess.run(['tar','-xzf',src.resolve(),'--strip-components=1','-C',dst.resolve()],check=True)
    check((dst/'VERSION').read_text().strip()=='26.3.0-devel','Mesa version')
if __name__=='__main__':extract(Path(sys.argv[1]),Path(sys.argv[2]))
