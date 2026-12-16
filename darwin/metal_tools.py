"""Inspect a local Windows Metal toolchain and recompile the embedded probe offline."""
import argparse
import json
import os
from pathlib import Path
import shutil
import subprocess
import tempfile

from air import compile_msl
from source import check, digest

ROOT = Path(__file__).resolve().parents[1]


def inspect(directory=None):
    check(os.name == 'nt', 'Windows developer tools required')
    if directory is None:
        compiler = shutil.which('metal')
        check(compiler, 'missing metal.exe')
        directory = Path(compiler).resolve().parent
    directory = directory.resolve(strict=True)
    tools = [directory/(n+'.exe') for n in ('metal', 'metallib', 'amdgpu-nt')]
    check(all(p.is_file() and p.resolve().parent == directory for p in tools), 'incomplete Metal toolchain')
    build = ROOT/'build'
    build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build) as name:
        work = Path(name)
        env = dict(os.environ, TMP=name, TEMP=name, TMPDIR=name, CLANG_MODULE_CACHE_PATH=str(work/'modules'))
        def call(*argv, allow_missing=False):
            p = subprocess.run(argv, cwd=work, env=env, capture_output=True, timeout=45, text=True)
            if allow_missing and p.returncode == 1 and 'unknown architecture' in p.stderr.lower():
                return 'unknown'
            check(p.returncode == 0 and not p.stderr.strip(), 'Metal tool or target query failed')
            return p.stdout.strip()

        # The first pass must use the same compiler and linker as the assembly scripts.
        for key, exe in zip(('metal', 'metallib'), tools):
            path = shutil.which(key)
            check(path and Path(path).samefile(exe), 'prepend the intended tools bin directory to PATH')
        proof = compile_msl(ROOT/'X5Devices.m', work)
        other = compile_msl(ROOT/'X5Devices.m', work/'different-build-root')
        check(proof == other, 'AIR or metallib depends on working directory')
        metal, link, driver = tools
        call(metal, '-std=macos-metal2.4', '-Werror', '-c', 'probe.metal', '-o', 'second.air')
        call(link, 'second.air', '-o', 'second.metallib')
        check(digest(work/'second.metallib') == proof['library'], 'metallib differs between compiler paths')
        check(call(metal, '--version').splitlines()[0] == proof['compiler'], 'compiler version changed')
        advertised = call(driver, '-available-archs', 'macos', '26.0').split()
        amd = sorted(token for token in advertised if token.startswith('amdgpu_'))
        check(len(amd) == len(set(amd)) and amd, 'invalid AMD target list')
        for name in ('amdgpu_gfx1030', 'amdgpu_gfx1032'):
            check(name in amd and call(driver, '-available', name, 'macos', '26.0') == 'Yes',
                  'missing architecture control')
        arch = 'amdgpu_gfx1103'
        reply = call(driver, '-available', arch, 'macos', '26.0', allow_missing=True)
        check(reply in ('Yes', 'No', 'unknown') and (reply == 'Yes') == (arch in amd),
              'inconsistent gfx1103 architecture report')
        return dict(compiler=proof['compiler'], source=proof['source'], metallib=proof['library'],
                    air=proof['air'], compilations=3, platform='macos 26.0', amd_targets=amd, gfx1103=reply,
                    native_gpu_execution=False)


if __name__ == '__main__':
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('--bin', type=Path, help='expected tools bin directory, already first in PATH')
    print(json.dumps(inspect(p.parse_args().bin)))
