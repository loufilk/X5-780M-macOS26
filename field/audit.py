"""Check the published R600 reports and optionally a matching local artifact directory."""
import argparse
import hashlib
import json
from pathlib import Path
import re

ROOT=Path(__file__).resolve().parent.parent


def check(condition,reason):
    if not condition:
        raise ValueError(reason)


def digest(path):
    with path.open('rb') as f:
        return hashlib.file_digest(f,'sha256').hexdigest()


def main():
    p=argparse.ArgumentParser(description=__doc__)
    p.add_argument('--delivery',type=Path)
    args=p.parse_args()
    v=json.loads((ROOT/'docs/validation-R600.json').read_bytes())
    check(v['release']=='R600' and v['darwin_execution'] is False and v['native_install_ready'] is False,
          'unexpected release or evidence tier')
    for path,value in v['summaries'].items():
        src=(ROOT/path).resolve()
        check(src.is_relative_to(ROOT/'docs') and digest(src)==value,'report hash '+path)
    q=json.loads((ROOT/'docs/qualification-R600.json').read_bytes())
    b=json.loads((ROOT/'docs/batch-R440.json').read_bytes())
    check(q['macos_executed'] is False and q['isa']['executed'] is False and
          q['mock']['hardware'] is False and b['macos_executed'] is False,'execution label')
    check(len(q['completed'])==40 and q['physical_reference']['driver']=='Windows Vulkan','qualification')
    check(b['batches']==b['fence_waits']==128 and b['indirect']==3072 and b['snapshots']==768 and
          b['submissions']==1536 and len(b['sha256'])==6,'reference counts')
    files=v['payload_sha256']
    check(v['pair']['driver']==q['driver']==files['Runtime']['nvmtl/libvulkan_radeon.dylib'] and
          v['pair']['plugin']==q['plugin']==files['Runtime']['NVMTLDriver.bundle/Contents/MacOS/NVMTLDriver'],
          'runtime binding')
    for name,row in v['kernel']['modules'].items():
        check(row['sha256']==files['Kernel'][name+'.macho'],'module binding')
    for label,count in [('Kernel',10),('Runtime',22),('Field',5)]:
        check(len(files[label])==count,'artifact count')
        if args.delivery:
            base=(args.delivery/label).resolve()
            check(base.is_relative_to(args.delivery.resolve()) and base.is_dir(),'bad directory')
            entries={}
            for f in base.rglob('*'):
                check(not f.is_symlink() and f.resolve().is_relative_to(base),'indirect file')
                if f.is_file():
                    entries[f.relative_to(base).as_posix()]=digest(f)
            check(entries==files[label],'artifact mismatch '+label)
    stages=[]
    index=(ROOT/'docs/ROADMAP-R600.md').read_text(encoding='utf8')
    for end in re.findall(r'\]\(R([0-9]{3})\.md\)',index):
        content=(ROOT/'docs'/('R'+end+'.md')).read_text(encoding='utf8')
        items=[int(n) for n in re.findall(r'^- R([0-9]+)　',content,re.M)]
        check(items and items[-1]==int(end),'phase mismatch')
        stages.extend(items)
    check(stages==list(range(401,601)),'missing or repeated item')
    print('R401 through R600, 40 qualification entries and report bindings checked')
    if args.delivery:
        print('37 local development files matched the published manifest')
    print('Consistency only. No physical execution is inferred from report hashes.')


if __name__=='__main__':
    main()
