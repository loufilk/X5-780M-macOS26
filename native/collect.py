"""Check an existing operator log directory and a local staged Darwin pair, without running it."""
import argparse
import hashlib
import json
import os
import stat
from pathlib import Path
from results import TARGET, check, decode, exact, load
from session import STARTUP, ORDERS, digest, hashes, review

MAC = 'NVMTLDriver.bundle/Contents/MacOS/'
FILES = {'driver': 'nvmtl/libvulkan_radeon.dylib', 'plugin': MAC+'NVMTLDriver',
         'translator': MAC+'libnvmtl_translate.dylib', 'queue': 'X5Queue', 'render': 'X5Render',
         'probe': 'X5Devices', 'metallib': 'probe.metallib',
         **{name: 'Startup/'+name for name in STARTUP}}


def fingerprint(runtime, name, required=()):
    path = runtime/name
    check(path.is_relative_to(runtime) and '..' not in Path(name).parts and
          path.resolve(strict=True) == path and path.is_file(), 'missing or redirected '+name)
    with path.open('rb') as src:
        before = os.fstat(src.fileno())
        check(stat.S_ISREG(before.st_mode) and 0 < before.st_size <= 256 << 20, 'invalid size '+name)
        if required:
            check(before.st_size <= 16 << 20, 'oversized session tool '+name)
            data = src.read(before.st_size+1)
            check(len(data)==before.st_size and all(key in data for key in required),
                  'missing required command or readback output in '+name)
            value = hashlib.sha256(data).hexdigest()
        else:
            value = hashlib.file_digest(src, 'sha256').hexdigest()
        after = os.fstat(src.fileno())
    current = path.stat(follow_symlinks=False)

    def key(s):
        return (s.st_dev, s.st_ino, s.st_mode, s.st_size, s.st_mtime_ns)

    check(key(before) == key(after) == key(current) and path.resolve(strict=True) == path,
          'file changed while reading '+name)
    return value


def dependencies(pair):
    lock = decode(load(Path(__file__).resolve().parents[1]/'darwin/resources.json'))
    names = dict(lock['members'])
    check(pair['resources']['archive'] == lock['archive'] and pair['resources']['lookups'] == 16 and
          pair['resources']['translator'] == names.pop(FILES['translator']), 'translator identity')
    loader = names['nvmtl/libvulkan.1.4.362.dylib']
    names.update({'nvmtl/libvulkan.1.dylib': loader, 'nvmtl/libvulkan.dylib': loader,
                  'nvmtl/radeon_icd.json': pair['driver']['manifest']})
    check(len(names) == 10 and not set(names).intersection(FILES.values()), 'support file list')
    return names


def runtime_hashes(runtime, pair, version=3):
    expected = hashes(pair)
    check(expected.keys() == FILES.keys(), 'missing runtime roles')
    actual = {}
    capability = {'probe':(b'--metal-edges',b'metal_3d_grids',b'grid_sha256'),
                  'render':(b'--edges-graphics',b'--edges-compute',b'grid_sha256')}
    if version>=7:
        capability['probe']+=(b'--metal-relay',b'metal_indirect',b'producer_records',b'x5relay',
                              b'dispatchThreadgroupsWithIndirectBuffer:indirectBufferOffset:threadsPerThreadgroup:')
        capability['render']+=(b'--graphics-first',b'--compute-first',b'producer_records',
                               b'vkCreateSemaphore',b'vkCmdDispatchIndirect')
    for role, name in FILES.items():
        actual[role] = fingerprint(runtime, name, capability.get(role,()) if version>=6 else ())
        check(expected[role] == actual[role], 'changed '+role)
    for name, checksum in dependencies(pair).items():
        check(fingerprint(runtime, name) == checksum, 'changed '+name)
    if version>=6:
        actual['manifest'] = hashes(pair,version)['manifest']
    return actual


def collect(runtime, logs):
    check(not runtime.is_symlink() and not logs.is_symlink() and runtime.is_dir() and logs.is_dir(), 'directory')
    runtime = runtime.resolve(strict=True)
    logs = logs.resolve(strict=True)
    check(not logs.is_relative_to(runtime), 'keep captures outside the runtime')
    pair = decode(load(runtime/'pair.json'))
    supplied = decode(load(logs/'run.json'))
    check(type(supplied.get('events')) is list, 'event list required')
    modes = tuple(row['mode'] for row in supplied['events'])
    versions = [v for v, sequence in ORDERS.items() if modes == sequence]
    check(len(versions) == 1, 'missing, out of order or unknown operations')
    version = versions[0]
    order = ORDERS[version]
    exact(supplied, dict(target=TARGET, system='macOS 26 x86_64',
                         events=[dict(mode=k, exit=0) for k in order]))
    codes = {}
    for k, event in zip(order, supplied['events']):
        exact(event, dict(mode=k, exit=0))
        codes[k] = event['exit']
    check({p.name for p in logs.glob('*.stdout')} == {k+'.stdout' for k in order}, 'unexpected stdout files')
    output = {k: load(logs/(k+'.stdout')) for k in order}
    record = dict(schema=version, target=supplied['target'], system=supplied['system'], order=list(codes),
                  exit=codes, hashes=runtime_hashes(runtime, pair, version), stdout={k: digest(v) for k, v in output.items()})
    return record, review(pair, record, output)


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('runtime', type=Path)
    p.add_argument('logs', type=Path)
    p.add_argument('--emit', action='store_true', help='create session.json after all checks, never overwrite')
    args = p.parse_args()
    try:
        manifest, result = collect(args.runtime, args.logs)
        if args.emit:
            with (args.logs/'session.json').open('x', encoding='utf8', newline='\n') as f:
                f.write(json.dumps(manifest, indent=2)+'\n')
        print(json.dumps(result, indent=2))
    except (KeyError, ValueError, OSError, TypeError, RecursionError) as exc:
        p.error('rejected collection: '+str(exc))
