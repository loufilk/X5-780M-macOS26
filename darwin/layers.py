"""Apply the pinned Cobalt64, Phoenix and handle-retirement series to a fresh Mesa tree."""
from pathlib import Path
import sys,os,subprocess,json
from source import check,normalized
HERE=Path(__file__).resolve().parent
LOCK=json.loads((HERE/'layers.json').read_text())
def inputs(cobalt,phx,delta):
    groups={'cobalt':cobalt,'phoenix':phx,'local':delta.parent}
    for row in LOCK['series']:
        p=groups[row['group']]/row['file']
        check(normalized(p)==row['sha256'],'wrong layer '+p.name)
        yield p
def apply(root,cobalt,phx,delta=HERE.parent/'radv-darwin.diff'):
    root=root.resolve()
    check(not (root/'.git').exists(),'use an extracted tree')
    env=dict(os.environ,GIT_CEILING_DIRECTORIES=str(root.parent))
    paths=list(inputs(cobalt,phx,delta))
    check(len(paths)==17 and paths[-1].resolve()==delta.resolve(),'unexpected series')
    for rel,sha in LOCK['before'].items():
        file=root/rel
        check(normalized(file)==sha if sha else not file.exists(),'unexpected base '+rel)
    for file in paths:
        subprocess.run(['git','-c','core.autocrlf=false','apply','--whitespace=nowarn','-'],
            cwd=root,env=env,input=file.read_bytes().replace(b'\r\n',b'\n'),check=True)
    for rel,sha in LOCK['after'].items():check(normalized(root/rel)==sha,'overlay drift '+rel)
    print('verified',len(paths),'layers and',len(LOCK['after']),'affected files')
if __name__=='__main__':apply(*(Path(x) for x in sys.argv[1:]))
