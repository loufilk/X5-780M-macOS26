"""Six independent snapshots per batch. No Darwin driver execution."""
import argparse
import hashlib
import json
from pathlib import Path
import tempfile
from resident import ROOT, PINS, check, checked_output, decode, digests, encode


def validate(data):
    lines = data.decode('ascii').splitlines()
    check(len(lines) == 129, 'batch count')
    proof = list(digests())
    for i, line in enumerate(lines[:-1]):
        expected = dict(batch=i, reverse=i//64, digests=proof)
        check(encode(decode(line)) == encode(expected), 'wrong digest, direction or sequence')
    version = decode(lines[-1])['driver_version']
    check(type(version) is int and 0 < version < 2**32, 'driver version')
    check(encode(decode(lines[-1])) == encode(dict(device='1002:1900', driver_version=version)), 'device')
    return dict(reference='Windows AMD Vulkan', macos_executed=False, driver_version=version,
                batches=128, fence_waits=128, submissions=1536, indirect=3072,
                snapshots=768, bytes=3326976*128, sha256=proof, pins=PINS,
                output_sha256=hashlib.sha256(data).hexdigest())


def selftest():
    lines = [encode(dict(batch=i, reverse=i//64, digests=list(digests()))) for i in range(128)]
    lines.append(encode(dict(device='1002:1900', driver_version=1)))
    def test(rows):
        return validate(('\n'.join(rows)).encode('ascii'))
    check(test(lines)['snapshots']==768, 'reference')
    for changed in (lines[:-1], lines+[lines[-1]], lines[1:], [lines[1]]+lines[1:],
                    [lines[0].replace('"reverse":0','"reverse":1')]+lines[1:],
                    [lines[0].replace(list(digests())[2],'0'*64)]+lines[1:],
                    lines[:-1]+[lines[-1].replace(':1}',':true}')]):
        try:
            test(changed)
        except (ValueError, RuntimeError, SystemExit):
            continue
        raise AssertionError('accepted inconsistent batch')
    print('Seven corrupt batch records rejected, offline only')


if __name__=='__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    mode = parser.add_mutually_exclusive_group(required=True)
    mode.add_argument('--run-vulkan', type=Path, metavar='VULKAN_INCLUDE')
    mode.add_argument('--selftest', action='store_true')
    args = parser.parse_args()
    if args.selftest:
        selftest()
    else:
        build=ROOT/'build'
        build.mkdir(exist_ok=True)
        with tempfile.TemporaryDirectory(dir=build) as tmp:
            result=validate(checked_output(Path(tmp),args.run_vulkan.resolve(),'batch'))
            print(json.dumps(result,indent=2))
