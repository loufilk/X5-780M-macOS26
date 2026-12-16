"""Check both transport source variants and the symbols in the linked, unstripped Darwin image."""
from pathlib import Path
import json
import subprocess
import sys
from source import check, normalized

ROOT = Path(__file__).resolve().parent
LOCK = json.loads((ROOT/'transport_lock.json').read_text())
REQUIRED = {'_acd_sync_cs_bind', '_acd_sync_cs_wait_item', '_acd_kext_submit', '_acd_bo_free'}

def snapshot(tree, kind):
    src = tree/'src/amd/common/darwin'
    return {file: normalized(src/file) for file in LOCK[kind]}

def verify(tree, kind):
    check(snapshot(tree, kind) == LOCK[kind], 'wrong Mesa transport revision or target for '+kind)

def check_symbols(text):
    local = {parts[2] for line in text.splitlines() if len(parts := line.split()) == 3 and parts[1] == 't'}
    check(REQUIRED <= local, 'missing native transport implementation')

def compiled(work):
    verify(work/'mesa', 'darwin')
    image = work/'b/src/amd/vulkan/libvulkan_radeon.dylib'
    check_symbols(subprocess.check_output(['llvm-nm', '--defined-only', image], text=True, timeout=60))

def main(darwin, windows):
    compiled(darwin)
    verify(windows/'mesa', 'windows')
    for kind, folder in [('darwin', windows), ('windows', darwin)]:
        try:
            verify(folder/'mesa', kind)
        except ValueError:
            continue
        raise AssertionError('accepted wrong transport variant')
    for sym in REQUIRED:
        for code in ('T', 'U', 'd'):
            try:
                check_symbols('\n'.join('1000 '+(code if x == sym else 't')+' '+x for x in REQUIRED))
            except ValueError:
                continue
            raise AssertionError('missing transport implementation')
    print('Both Mesa transports verified; 2 swaps and 12 wrong symbol classes rejected')

if __name__ == '__main__':
    main(*(Path(v) for v in sys.argv[1:]))
