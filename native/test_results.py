"""Generated parser fixtures only. No GPU commands or native result files."""
from copy import deepcopy
import json
from pathlib import Path
import sys
from results import BACKEND, ROUTES, TARGET, PIXELS, check, decode, identity, verify


def fixtures(pair):
    capture = dict(schema=2, system='macOS 26 x86_64', target=TARGET, hashes=identity(pair),
                   exit={mode: 0 for _, mode, _, _ in ROUTES})
    data = {}
    seq = 0
    for i, (role, mode, gfx, comp) in enumerate(ROUTES):
        start = 0 if i % 2 == 0 else seq+2
        seq = max(seq, start) + gfx + comp + 7
        last = dict(service=1001, parent=1004, cu=12, rb=13, epoch=8, start=start, submitted=seq, retired=seq, graphics=gfx, compute=comp)
        if role == 'probe':
            data[mode] = [dict(metal_compute=8192, metal_simd=32),
                          dict(target=TARGET, metal_clear_blit=16, pixels_checked=PIXELS, guard_bytes=598016, roundtrip_pixels=589824),
                          dict(target=TARGET, metal_draw=16, pixels_checked=PIXELS, raster_pixels=240687, guard_bytes=598016, roundtrip_pixels=589824),
                          dict(last, target=TARGET, paired_radv=True, verified_buffers=33, plugin_submissions=33, refusals=0,
                               precompiled=mode == 'precompiled')]
        elif role == 'render':
            data[mode] = [dict(last, backend=BACKEND, dedicated=bool(comp), submissions=35,
                               draw_pixels=PIXELS, clear_pixels=PIXELS, compute_records=24576, cache_imports=1, raster_pixels=240687, guard_bytes=1196032, roundtrip_pixels=1179648)]
        else:
            data[mode] = [dict(last, backend=BACKEND, words=2113536 if mode == 'dual-soak' else 16384)]
    return capture, data


def tests(pair):
    cap, logs = fixtures(pair)
    def run(record, entries):
        return verify(pair, record, lambda mode: '\n'.join(map(json.dumps, entries[mode]))+'\n')
    ok = run(cap, logs)
    check(ok['minimum_submissions'] == 398 and not ok['hardware_attested'], 'success fixture')
    logs['native'][0]['metal_simd'] = 64
    check(run(cap, logs) == ok, 'width')
    rejected = 0

    def refuse(fn):
        nonlocal rejected
        try:
            fn()
        except (ValueError, KeyError, TypeError):
            rejected += 1
        else:
            raise RuntimeError('accepted incorrect transcript')

    for key in cap['hashes']:
        v = deepcopy(cap)
        v['hashes'][key] = 'mismatch'
        refuse(lambda: run(v, logs))
    for mode, rows in logs.items():
        for code in (-1, False, 0.0):
            v = deepcopy(cap)
            v['exit'][mode] = code
            refuse(lambda: run(v, logs))
        for bad in ([], rows+rows, [dict(hardware=False)], [dict(backend='Windows Vulkan')]):
            refuse(lambda: run(cap, {**logs, mode: bad}))
        for index, row in enumerate(rows):
            for key in row:
                bad = deepcopy(rows)
                del bad[index][key]
                refuse(lambda: run(cap, {**logs, mode: bad}))
                for value in (None, -1, 2**64, 'yes', 1.0, not row[key]):
                    bad[index][key] = value
                    refuse(lambda: run(cap, {**logs, mode: bad}))
        for fields in (dict(service=0),dict(parent=0),dict(service=1004),dict(service=1003),
                       dict(parent=1005),dict(cu=11),dict(rb=0),dict(rb=15),dict(epoch=1), dict(submitted=1, retired=1), dict(retired=0),
                       dict(graphics=0), dict(graphics=1, compute=0), dict(compute=2**63)):
            bad = deepcopy(rows)
            bad[-1].update(fields)
            refuse(lambda: run(cap, {**logs, mode: bad}))
    for mode in ("native","precompiled"):
        altered=deepcopy(logs)
        altered[mode][-1]["refusals"]=1
        refuse(lambda: run(cap,altered))
    for number in (32, 34):
        altered = deepcopy(logs)
        altered['precompiled'][-1]['plugin_submissions'] = number
        refuse(lambda: run(cap, altered))
    mixed = deepcopy(logs)
    mixed['native-compute'][0]['compute'] = 2
    refuse(lambda: run(cap, mixed))
    refuse(lambda: decode('{"epoch":1,"epoch":1}'))
    refuse(lambda: decode('{"exit":{"native":0,"native":0}}'))
    refuse(lambda: verify(pair, cap, lambda mode: '{"ok":true}\n\n'))
    print('Parser fixtures only, rejected', rejected, 'malformed transcripts')


if __name__ == '__main__':
    tests(decode(Path(sys.argv[1]).read_text(encoding='utf-8')))
