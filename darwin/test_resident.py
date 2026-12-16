"""Offline coverage of the Windows reference reader. Never starts a graphics workload."""
from copy import deepcopy
import json
from pathlib import Path
import sys

from resident import CYCLES, audit, check, decode, digests, expected, parse


def test(path):
    original = decode(path.read_text(encoding='utf8'))
    audit(original)
    rejected = 0

    def refuse(fn, *args):
        nonlocal rejected
        try:
            fn(*args)
        except (ValueError, KeyError, TypeError):
            rejected += 1
        else:
            raise AssertionError('accepted altered resident record')

    for key in original:
        changed = deepcopy(original)
        del changed[key]
        refuse(audit, changed)
    for field, value in (('devices', True), ('queues', 1), ('cycles', 255),
                         ('macos_executed', 0), ('macos_executed', True),
                         ('digest_matches', 1535), ('positions', 2468095),
                         ('physical_reference', 'Metal'),
                         ('executable_output_sha256', '0'*64)):
        refuse(audit, {**original, field:value})
    for k in original['reviewed_spirv']:
        changed = deepcopy(original)
        changed['reviewed_spirv'][k] = '0'*64
        refuse(audit, changed)
    for k,v in original['driver'].items():
        changed = deepcopy(original)
        changed['driver'][k] = v+1 if type(v) is int else '1002:15bf'
        refuse(audit, changed)
    for v in (0, -1, 1 << 32, True, 0.5, None):
        refuse(expected, v)

    def line(obj):
        return (json.dumps(obj, separators=(',', ':'))+'\r\n').encode('ascii')

    lines = [line(dict(cycle=n, digests=list(digests()))) for n in range(CYCLES)]
    tail = line(original['driver'])
    wire = b''.join(lines)+tail
    check(parse(wire) == original, 'valid fixture differs')
    for packet in (b'', wire+tail, wire[:-len(tail)], wire[len(lines[0]):],
                   lines[0]+wire, wire.replace(lines[2],lines[3],1),
                   wire.replace(lines[0],lines[0].replace(b'"cycle":0',b'"cycle":false'),1),
                   wire.replace(b'"cycle":0',b'"cycle":0,"cycle":0',1),
                   wire.replace(b'"device":',b'"device":"1002:1900","device":',1),
                   wire.replace(b'"transfers":1536',b'"transfers":1535',1)):
        refuse(parse, packet)
    for cycle in (0, CYCLES//2, CYCLES-1):
        for i in range(6):
            bad = json.loads(lines[cycle])
            bad['digests'][i] = '0'*64
            refuse(parse, wire.replace(lines[cycle],line(bad),1))
    refuse(decode, '{"ok":true,"ok":true}')
    audit(original)
    print('Resident reference rejected', rejected, 'altered inputs, no GPU access')


if __name__ == '__main__':
    test(Path(sys.argv[1]))
