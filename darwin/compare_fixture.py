"""Compare trusted, independently built Windows R400.1 fixtures. No DLL is loaded."""
import argparse
import json
from pathlib import Path
import struct

from source import check, digest
from transport_lock import verify


def inspect(data):
    check(len(data) >= 64 and data[:2] == b'MZ', 'missing DOS header')
    p = int.from_bytes(data[60:64], 'little')
    check(64 <= p <= len(data)-24 and data[p:p+4] == b'PE\0\0', 'missing PE header')
    machine, count, time, _, _, size, flags = struct.unpack_from('<HHIIIHH', data, p+4)
    first = p+24+size
    check(machine == 0x8664 and flags & 0x2000 and 0 < count <= 96 and
          size >= 168 and first+count*40 <= len(data), 'expected x86_64 DLL')
    check(not time, 'nonzero PE timestamp')
    check(data[p+24:p+26] == b'\x0b\x02', 'PE32+ required')
    directory, length = struct.unpack_from('<II', data, p+24+112+6*8)
    check(directory and length == 28, 'unexpected LLVM debug directory')
    found = 0
    for i in range(count):
        name, virtual, rva, raw, pos = struct.unpack_from('<8sIIII', data, first+40*i)
        if name != b'.buildid':
            continue
        found += 1
        check(directory == rva and virtual >= 53 and raw >= virtual and
              first+count*40 <= pos <= len(data)-raw, 'unexpected .buildid layout')
        check(data[pos+4:pos+8] == b'\0'*4, 'nonzero debug timestamp')
        check(data[pos+28:pos+32] == b'RSDS', 'expected LLVM CodeView record')
    check(found == 1, 'expected one LLVM build record')
    return dict(bytes=len(data), pe_timestamp=0, debug_timestamp=0)


def compare(left, right):
    files = []
    for parent in (left, right):
        work = parent.resolve(strict=True)
        image = (work/'b/src/amd/vulkan/vulkan_radeon.dll').resolve(strict=True)
        check(image.is_relative_to(work), 'unexpected path')
        verify(work/'mesa', 'windows')
        check(digest(image) == (work/'mock.sha256').read_text().strip(), 'mock digest mismatch')
        files.append(image)
    check(not files[0].samefile(files[1]), 'use two different build outputs')
    content = files[0].read_bytes()
    check(content == files[1].read_bytes(), 'whole DLL comparison failed')
    return dict(inspect(content), sha256=digest(files[0]), hardware=False, loaded=False)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('first', type=Path)
    parser.add_argument('second', type=Path)
    args = parser.parse_args()
    print(json.dumps(compare(args.first, args.second), indent=2))
