"""Stage the rebuilt provider next to a new development bundle and recheck both."""
from pathlib import Path
from stage import stage,inspect
from source import digest,check
from manifest import LIB
from pages import verify
def prepare(work,runtime,files):
    report=stage(work,runtime/'nvmtl')
    for name in [LIB,'radeon_icd.json']:
        path='nvmtl/'+name
        check(path not in files,'duplicate runtime component')
        files[path]=digest(runtime/path)
    return report
def guard(runtime,report,files):
    folder=runtime/'nvmtl'
    check(inspect(folder)==report,'runtime ICD mismatch')
    for name in (LIB,'radeon_icd.json'):
        key='nvmtl/'+name
        check(digest(runtime/key)==files.get(key),'runtime provider was overwritten')
    return True
