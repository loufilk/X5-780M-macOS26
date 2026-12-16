"""Rebuild Phoenix kernel objects offline. Optional unsigned link and recovery import check.

Use a trusted compiler, linker and local source trees. No signing, system target,
firmware, installed headers or device handles are used. Output is unbundled.
"""
import argparse
from pathlib import Path
import json
import os
import plistlib
import struct
import subprocess
import sys
import tempfile

HERE = Path(__file__).resolve().parent
ROOT = HERE.parent
sys.path.insert(0, str(ROOT))
from apply26 import check, digest, patch_data

UNITS = {
    'phxbringup': ('PhxBringup.cpp', 'kmod_info.c'),
    'phxaccel': ('accel/phxfb.cpp', 'accel/phxagdc.cpp', 'accel/nvrm-accel.cpp'),
}
PATCHES = {
    'src/phxbringup/PhxBringup.cpp': 'gpu',
    'src/phxaccel/accel/phxfb.cpp': 'frame',
    'src/phxaccel/accel/phxagdc.cpp': 'agdc',
    'src/phxaccel/accel/nvrm-accel.cpp': 'present',
}
NAMES = {'phxbringup': 'PhxBringup', 'phxaccel': 'PhxAccel'}
CLASSES = {'phxbringup': {'PhxBringup'}, 'phxaccel': {'PhxAMDFB', 'NMXAccel'}}
PINS = json.loads((HERE/'kernel.json').read_text(encoding='utf8'))


def local(root, relative, binary=False):
    path = root/relative
    check(path.resolve(strict=True) == path and path.is_file() and
          path.is_relative_to(root), 'missing or redirected input '+relative)
    data = path.read_bytes()
    return data if binary else data.replace(b'\r\n', b'\n')


def header_digest(headers):
    check(headers.resolve(strict=True) == headers, 'redirected kernel headers')
    pairs = {}
    for path in sorted(headers.rglob('*')):
        check(not path.is_symlink(), 'symlink in kernel headers')
        if path.is_file():
            rel = path.relative_to(headers).as_posix()
            pairs[rel] = digest(local(headers, rel))
    return digest(json.dumps(pairs, sort_keys=True).encode('utf8'))


def narrow(mod, raw):
    info = plistlib.loads(raw)
    personalities = list(info['IOKitPersonalities'].values())
    expected = CLASSES[mod]
    check(info['CFBundleExecutable'] == NAMES[mod] and len(personalities) == len(expected) and
          {v['IOClass'] for v in personalities} == expected, 'unexpected kernel class')
    for item in personalities:
        check(item.get('IOProviderClass') == 'IOPCIDevice' and
              '0x19001002' in item.get('IOPCIMatch', '').split() and
              'IOPCIPrimaryMatch' not in item and 'IOPCISecondaryMatch' not in item, 'unexpected matcher')
        item['IOPCIPrimaryMatch'] = '0x19001002'
        item['IOPCISecondaryMatch'] = '0x50081d05'
        del item['IOPCIMatch']
    return plistlib.dumps(info, sort_keys=False)


def stage(base, sdk, root):
    check(header_digest(sdk/'Headers') == PINS['headers'], 'kernel header drift')
    lib = local(sdk, 'Library/x86_64/libkmod.a', True)
    check(digest(lib) == PINS['kmod'], 'libkmod drift')
    (root/'libkmod.a').write_bytes(lib)
    for rel, expected in PINS['source'].items():
        data = local(base, rel)
        check(digest(data) == expected, 'kernel source drift '+rel)
        path = root/rel
        check(path.resolve().is_relative_to(root), 'invalid source destination')
        if rel in PATCHES:
            data = patch_data(PATCHES[rel], path.name, data)
        if path.name == 'Info.plist':
            data = narrow(path.parent.name, data)
        path.parent.mkdir(exist_ok=True, parents=True)
        with path.open('xb') as f:
            f.write(data)
    for rel, expected in PINS['headers_x5'].items():
        data = local(ROOT, rel)
        check(digest(data) == expected and rel == Path(rel).name, 'header drift '+rel)
        with (root/rel).open('xb') as f:
            f.write(data)


def cross(base, sdk, dest, linker=None, collections=None):
    check(not dest.exists() and not dest.is_symlink() and dest.parent.is_dir(), 'new output required')
    check(linker or not collections, 'import comparison needs a kernel linker')
    for origin in (base, sdk, ROOT, collections):
        if origin:
            check(not dest.is_relative_to(origin), 'keep output outside the source and SDK trees')
    with tempfile.TemporaryDirectory(dir=dest.parent) as tmp:
        build = Path(tmp)
        src, out = build/'src-tree', build/'outputs'
        src.mkdir()
        out.mkdir()
        stage(base, sdk, src)
        env = dict(os.environ, TMP=tmp, TEMP=tmp, TMPDIR=tmp, CLANG_MODULE_CACHE_PATH=tmp)
        def run(*args):
            subprocess.run(args, cwd=build, env=env, check=True, timeout=130,
                           stdin=subprocess.DEVNULL, stdout=sys.stderr)
        report = dict(target='X5HP4NAG', arch='x86_64', objects={}, modules={}, loaded=False,
                      signed=False, kernel_execution=False, recovery=None)
        flags = ['-target', 'x86_64-apple-macos11', '-mkernel', '-nostdinc', '-I'+str(sdk/'Headers'),
                 '-DKERNEL', '-DKERNEL_PRIVATE', '-DDRIVER_PRIVATE', '-DAPPLE', '-DNeXT',
                 '-fno-builtin', '-fno-common', '-O2', '-I'+str(src), '-I'+str(src/'src'),
                 '-Wall', '-Werror', '-Wno-unused-parameter']
        cxx = ['-mllvm', '-disable-atexit-based-global-dtor-lowering', '-std=c++17',
               '-fapple-kext', '-fno-rtti', '-fno-exceptions', '-Wno-inconsistent-missing-override']
        inputs = {}
        for mod, units in UNITS.items():
            path = src/'src'/mod
            objects = []
            for file in units:
                opt = flags.copy()
                cpp = file.endswith('.cpp')
                if cpp:
                    opt.extend(cxx)
                if mod == 'phxaccel':
                    opt.append('-I'+str(path))
                if file == 'accel/nvrm-accel.cpp':
                    opt.extend(['-DNMX_ACCEL', '-DNM_TAHOE', '-DPHX_FB',
                                '-Wno-unused-function', '-Wno-unused-variable'])
                    opt.extend('-I'+str(path/p) for p in ('accel', 'accel/iofam', 'accel/re'))
                obj = out/(mod+'-'+Path(file).stem+'.o')
                run(env.get('CXX', 'clang++') if cpp else env.get('CC', 'clang'), *opt,
                    '-c', path/file, '-o', obj)
                data = obj.read_bytes()
                magic, cpu, _, kind = struct.unpack_from('<4I', data)
                check((magic, cpu, kind) == (0xfeedfacf, 0x1000007, 1), 'not a Darwin x86_64 object')
                report['objects'][obj.name] = digest(data)
                objects.append(obj.relative_to(build).as_posix())
            if linker:
                from kernel_image import inspect
                name = NAMES[mod]
                image = out/(name+'.macho')
                run(linker, '-arch', 'x86_64', '-kext', '-platform_version', 'macos', '11.0', '11.0',
                    '-Z', '-o', image.relative_to(build).as_posix(), *objects, 'src-tree/libkmod.a')
                info = (path/'Info.plist').read_bytes()
                record, imports = inspect(image.read_bytes(), info)
                check(record['import_list_sha256'] == PINS['imports'][mod], 'kernel import drift '+mod)
                report['modules'][name] = record
                inputs[name] = (plistlib.loads(info)['OSBundleLibraries'], imports)
            (out/(NAMES[mod]+'.plist')).write_bytes((path/'Info.plist').read_bytes())
        if linker:
            report['linker'] = digest(linker.read_bytes())
        if collections:
            from kernel_imports import audit
            report['recovery'] = audit(inputs, collections)
        (out/'kernel-report.json').write_text(json.dumps(report, indent=2)+'\n', encoding='utf8', newline='\n')
        check(not dest.exists(), 'output appeared')
        out.rename(dest)
        return report


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    for arg in ('base', 'kernel_sdk', 'out'):
        p.add_argument(arg, type=Path)
    p.add_argument('--linker', type=Path, help='trusted cctools ld64 executable with -kext support')
    p.add_argument('--collections', type=Path, help='local 25G83 recovery files, see build notes')
    a = p.parse_args()
    check(not a.out.is_symlink(), 'linked output')
    print(json.dumps(cross(a.base.resolve(strict=True), a.kernel_sdk.resolve(strict=True), a.out.resolve(),
                           a.linker.resolve(strict=True) if a.linker else None,
                           a.collections.resolve(strict=True) if a.collections else None), indent=2))
