"""Synthetic in-memory transcripts only. No device, process execution or native logs."""
from copy import deepcopy
import json
from pathlib import Path
import sys
from results import ROUTES, TARGET, check, decode, load
from test_results import fixtures
from session import EARLY, ORDER, MAX, digest, hashes, review


def example(pair):
    _, rows = fixtures(pair)
    for _, mode, _, _ in ROUTES:
        summary = rows[mode][-1]
        for field in ('start', 'submitted', 'retired'):
            if summary[field]:
                summary[field] += 268
    k = dict(service=1001, parent=1004, epoch=8)
    rows['files'] = [dict(mode='files', pinned=9, payloads=18, device_calls=0)]
    for mode, phase in [('cold', 1), ('firmware-ready', 2), ('queues', 3), ('stable', 3), ('final', 3)]:
        rows[mode] = [dict(k, mode='registry', boards=1, services_min=1, linked=True,
                           client_opens=0, selectors=0, phase=phase, startup=2 if phase > 1 else 0,
                           boot=2 if phase > 1 else 0, mes=2 if phase == 3 else 0, online=1, held=0,
                           debug=1, ready=int(phase == 3), cu=12 if phase == 3 else 0, rb=13 if phase == 3 else 0,
                           vram_mib=256, window_mib=256)]
    rows['probe'] = [dict(k, mode='probe', phase=1, state=0, calls=2, firmware_writes=0)]
    rows['firmware'] = [dict(k, mode='firmware', ok=True, calls=439, failed_call=0, last_selector=121,
                             io_result=0, chunks=408, bytes=1620896, loads=17, driver_if=5, pmfw=7)]
    rows['scheduler'] = [dict(k, mode='scheduler', queues=3, packets=4, cursor=512, table_reads=264,
                              uploads=367, upload_words=77469)]
    for name, a, n in [('fixed-x5', 1, 8), ('repeat-x5', 9, 260)]:
        rows[name] = [dict(k, mode='direct-ib', cu=12, rb=13, ok=True, first=a, last=a+n-1,
                           graphics=n//2, compute=n//2, submits=n, waits=n, passed=n, words=n*4096,
                           phase=0, mismatch=4096, selector=6, io_result=0)]
    logs = {name: '\n'.join(map(json.dumps, rows[name]))+'\n' for name in ORDER}
    record = dict(schema=3, target=TARGET, system='macOS 26 x86_64', order=list(ORDER),
                  hashes=hashes(pair), exit=dict.fromkeys(ORDER, 0),
                  stdout={name: digest(logs[name]) for name in ORDER})
    return record, logs


def tests(pair):
    record, logs = example(pair)
    ok = review(pair, record, logs)
    check(ok['minimum_submissions'] == 666 and ok['stages'] == 18 and
          ok['direct_words'] == 1097728 and not ok['hardware_attested'] and not ok['probes_launched'],
          'invalid positive fixture')
    rejected = 0

    def refuse(cap, data):
        nonlocal rejected
        try:
            review(pair, cap, data)
        except (ValueError, TypeError, KeyError):
            rejected += 1
        else:
            raise RuntimeError('accepted a corrupted session')

    def altered(mode, contents):
        cap = deepcopy(record)
        cap['stdout'][mode] = digest(contents)
        refuse(cap, {**logs, mode: contents})

    for i, mode in enumerate(ORDER):
        cap = deepcopy(record)
        cap['order'][i] = ORDER[(i+1) % len(ORDER)]
        refuse(cap, logs)
        for status in (-1, 1, 0.0, False, None):
            cap = deepcopy(record)
            cap['exit'][mode] = status
            refuse(cap, logs)
        refuse(record, {k: v for k, v in logs.items() if k != mode})
        refuse(record, {**logs, mode: logs[mode].rstrip()})
        for log in ('', logs[mode]*2, 'mock\n'+logs[mode], '{"mode":"x","mode":"x"}'):
            altered(mode, log)
    for name in record['hashes']:
        cap = deepcopy(record)
        cap['hashes'][name] = '0'*64
        refuse(cap, logs)
    for mode in EARLY+('final',):
        row = decode(logs[mode])
        altered(mode, json.dumps(dict(row, extra='ignored')))
        for k, v in row.items():
            altered(mode, json.dumps({z: x for z, x in row.items() if z != k}))
            for bad in (None, -1, MAX, float(v) if type(v) in (bool, int) else True):
                altered(mode, json.dumps({**row, k: bad}))
    for mode, edit in [('firmware', dict(driver_if=0)), ('firmware', dict(pmfw=0xffffffff)),
                       ('repeat-x5', dict(first=8)), ('repeat-x5', dict(last=267)),
                       ('fixed-x5', dict(first=2)), ('scheduler', dict(queues=2)),
                       ('stable', dict(rb=7)), ('final', dict(epoch=9)), ('queues', dict(cu=8)),
                       ('native-submit', dict(submitted=268, retired=268)),
                       ('native-submit', dict(submitted=269, retired=269))]:
        altered(mode, json.dumps(dict(decode(logs[mode]), **edit)))
    for key in ('service', 'parent', 'epoch', 'rb'):
        data = logs.copy()
        cap = deepcopy(record)
        for _, mode, _, _ in ROUTES:
            lines = data[mode].splitlines()
            last = decode(lines[-1])
            last[key] += 1
            lines[-1] = json.dumps(last)
            data[mode] = '\n'.join(lines)+'\n'
            cap['stdout'][mode] = digest(data[mode])
        refuse(cap, data)
    print('Session fixtures only, rejected', rejected, 'corrupt records across 18 steps')


if __name__ == '__main__':
    tests(decode(load(Path(sys.argv[1]))))
