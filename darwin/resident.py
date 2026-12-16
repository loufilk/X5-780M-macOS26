"""Optional long-lived Windows AMD Vulkan reference, or an offline record audit."""
import argparse
import hashlib
import json
import os
from pathlib import Path
import subprocess
import tempfile

from relay_run import (ROOT, STAGES, EDGE, MODULE, compile_edge, compile_relay,
                       translate, digests)
from source import check, digest

PINS = {name: value[1] for name, value in STAGES.items()}
PINS.update(relay=MODULE, edge=EDGE)
CYCLES = 256


def encode(value):
    return json.dumps(value, sort_keys=True, separators=(',', ':'), allow_nan=False)


def decode(data):
    def distinct(pairs):
        obj = dict(pairs)
        check(len(obj) == len(pairs), 'duplicate field in resident record')
        return obj
    return json.loads(data, object_pairs_hook=distinct)


def expected(version):
    check(type(version) is int and 0 < version < 1 << 32, 'bad AMD driver version')
    return dict(device='1002:1900', driver_version=version,
                bytes=3326976*CYCLES, transfers=6*CYCLES,
                graphics_first_indirect=12*CYCLES, compute_first_indirect=12*CYCLES,
                direction_changes=5*CYCLES)


def parse(output):
    # Serializing with sorted keys also distinguishes booleans from integers.
    lines = output.decode('ascii').splitlines()
    check(len(lines) == CYCLES+1, 'incomplete resident run')
    proof = list(digests())
    for i, line in enumerate(lines[:-1]):
        obj = decode(line)
        check(encode(obj) == encode(dict(cycle=i, digests=proof)), 'wrong digest or order at cycle '+str(i))
    last = decode(lines[-1])
    check(encode(last) == encode(expected(last['driver_version'])), 'resident queue totals')
    return dict(physical_reference='Windows AMD Vulkan', macos_executed=False,
                devices=1, queues=2, cycles=CYCLES, digest_matches=6*CYCLES,
                positions=9641*CYCLES, readback_sha256=proof,
                reviewed_spirv=dict(PINS), driver=last,
                executable_output_sha256=hashlib.sha256(output).hexdigest())


def audit(report):
    # Recreate the wire bytes, including the Windows C runtime's CRLF.
    # This verifies consistency only. No report can prove device execution.
    tail = expected(report['driver']['driver_version'])
    records = [dict(cycle=n, digests=list(digests())) for n in range(CYCLES)]
    lines = [json.dumps(row, separators=(',', ':')) for row in records+[tail]]
    out = ('\r\n'.join(lines)+'\r\n').encode('ascii')
    check(encode(parse(out)) == encode(report), 'inconsistent Windows reference report')


def checked_output(tmp, include, source):
    check(source in ("resident", "batch"), "unrecognized reference program")
    check(os.name == 'nt', 'physical mode requires Windows')
    profile = translate(ROOT/'X5Devices.m', tmp)
    compile_relay(tmp, profile)
    compile_edge(tmp, profile)
    env = {k:v for k,v in os.environ.items()
           if not k.upper().startswith(('RADV_', 'MESA_', 'X5_', 'VK_', 'AMD_'))}
    env.update(TEMP=str(tmp), TMP=str(tmp), TMPDIR=str(tmp),
               XDG_CACHE_HOME=str(tmp), X5_TEST_COMPUTE='1')
    exe = tmp/(source+'.exe')
    subprocess.run([env.get('CXX', 'clang++'), '-std=c++17', '-O2',
                    '-Werror', '-Wall', '-Wextra', '-Wno-missing-field-initializers',
                    '-I'+str(ROOT), '-I'+str(include), ROOT/'native'/(source+'.cpp'),
                    '-lvulkan-1', '-lbcrypt', '-o', exe],
                   cwd=tmp, env=env, timeout=130, check=True)
    for key, pin in PINS.items():
        check(digest(tmp/(key+'.spv')) == pin, 'changed module '+key)
    result = subprocess.run([exe, '--run-vulkan'], cwd=tmp, env=env,
                            stdout=subprocess.PIPE, timeout=360, check=True)
    return result.stdout


def reference(tmp, include):
    report = parse(checked_output(tmp, include, "resident"))
    audit(report)
    return report


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--run-vulkan', metavar='VULKAN_INCLUDE', type=Path)
    mode.add_argument('--audit', metavar='REPORT', type=Path)
    args = parser.parse_args()
    if args.audit is not None:
        audit(decode(args.audit.read_bytes()))
        print('Resident report is internally consistent. Offline audit only.')
    else:
        build = ROOT/'build'
        build.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=build) as d:
            print(json.dumps(reference(Path(d), args.run_vulkan.resolve()), indent=2))
