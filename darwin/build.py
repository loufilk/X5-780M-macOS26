"""Build only on a fresh tree. This command has no install target."""
from pathlib import Path
import argparse,json,os,subprocess
from source import check,extract,normalized
from layers import apply
from configure import setup
from icd import audit
HERE=Path(__file__).resolve().parent
def extra(tree):
    for name in ('X5Progress.h','X5Binding.h'):
        header=tree/'src/amd/common/darwin'/name
        with header.open('xb') as f:
            f.write((HERE.parent/name).read_bytes().replace(b'\r\n',b'\n'))
    for name in ('cpu','aco','ownership','board','lifetime','sync','submit','contract','startup','display','progress','lost','rings','ordering','dependencies','no_replay','signals','watermark','allocation','host_import','mapping','cpumap','hello_width','sentinel','context_reply','service_selection','binding','device_binding','atomic_payloads','available','incarnation','cs_identity','dependency_budget','ib_preflight','bo_identity','close_mappings','wait_snapshot'):
        delta=HERE/(name+'.diff')
        subprocess.run(['git','-c','core.autocrlf=false','apply','--whitespace=nowarn','-'],
            cwd=tree,input=delta.read_bytes().replace(b'\r\n',b'\n'),
            env=dict(os.environ,GIT_CEILING_DIRECTORIES=str(tree.parent)),check=True)
    from transport_lock import verify
    verify(tree, 'darwin')
def main():
    parser=argparse.ArgumentParser(description=__doc__)
    for arg in ['archive','cobalt','phoenix','sdk','work']:parser.add_argument(arg,type=Path)
    parser.add_argument('-j',type=int,default=8)
    a=parser.parse_args()
    check(1<=a.j<=64,'jobs')
    work=a.work.resolve()
    work.mkdir(exist_ok=False)
    temp=work/'tmp';temp.mkdir()
    os.environ.update(TEMP=str(temp),TMP=str(temp),TMPDIR=str(temp),PYTHONDONTWRITEBYTECODE='1')
    tree=work/'mesa';build=work/'b'
    extract(a.archive,tree)
    apply(tree,a.cobalt,a.phoenix)
    extra(tree)
    setup(tree,build,a.sdk.resolve())
    subprocess.run(['ninja','-C',build,'-j',str(a.j)],check=True)
    info=audit(build/'src/amd/vulkan/libvulkan_radeon.dylib')
    (work/'icd.json').write_text(json.dumps(info,indent=2)+'\n')
    print(json.dumps(info))
if __name__=='__main__':main()
