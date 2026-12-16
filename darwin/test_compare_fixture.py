"""Exercise the timestamp checks on an in-memory copy. Never writes or loads the DLL."""
from pathlib import Path
import struct
import sys

from compare_fixture import compare, inspect
from source import check, digest


def test(first, second):
    report = compare(first, second)
    path = first/'b/src/amd/vulkan/vulkan_radeon.dll'
    data = bytearray(path.read_bytes())
    before = inspect(data)
    rejected = 0

    def refuse(fn, *args):
        nonlocal rejected
        try:
            fn(*args)
        except ValueError:
            rejected += 1
        else:
            raise AssertionError('accepted changed or non-independent fixture')

    refuse(compare, first, first)
    for n in (0, 32, 63, 64, 127, 200, 500, 3000):
        refuse(inspect, data[:n])
    p = struct.unpack_from('<I', data, 60)[0]
    # The LLVM CodeView directory directly precedes the RSDS record.
    marker = data.find(b'.buildid', p+24, p+24+struct.unpack_from('<H', data, p+20)[0]+40*96)
    check(marker >= 0, 'LLVM build record')
    debug = struct.unpack_from('<I', data, marker+20)[0]
    for offset in (p+8, debug+4):
        for bit in range(32):
            byte = offset+bit//8
            data[byte] ^= 1 << (bit%8)
            refuse(inspect, data)
            data[byte] ^= 1 << (bit%8)
    check(before == inspect(data) and path.read_bytes() == data and
          digest(path) == report['sha256'] and rejected == 73, 'timestamp regression')
    print('Rejected one alias, eight truncations and 64 timestamp bit changes, no DLL load')


if __name__ == '__main__':
    test(*(Path(s) for s in sys.argv[1:]))
