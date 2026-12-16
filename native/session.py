"""Validate one ordered Darwin development run offline. Never opens a device or executes probes."""
import argparse
import hashlib
import json
from pathlib import Path
import re
from results import EDGE_ROUTES, RELAY_ROUTES, ROUTES, TARGET, check, decode, exact, identity, load, verify

STARTUP = ('X5Preflight', 'X5Boot', 'X5Mes', 'X5Ring')
EARLY = ('files', 'cold', 'probe', 'firmware', 'firmware-ready', 'scheduler', 'queues',
         'fixed-x5', 'repeat-x5', 'stable')
ORDER = EARLY + tuple(mode for _, mode, _, _ in ROUTES) + ('final',)
V4 = ORDER[:-1] + ('native-volume', 'idle', 'final')
CURRENT = V4[:-2] + ('metal-volume', 'idle', 'final')
V6 = CURRENT[:-2] + tuple(mode for _, mode, _, _ in EDGE_ROUTES) + ('idle', 'final')
V7 = V6[:-2] + tuple(mode for _, mode, _, _ in RELAY_ROUTES) + ('idle', 'final')
ORDERS = {3: ORDER, 4: V4, 5: CURRENT, 6: V6, 7: V7}
MAX = 2**64 - 1


def number(value, low=1, high=MAX-1):
    check(type(value) is int and low <= value <= high, 'out of range or invalid integer type')
    return value


def hashes(pair, version=3):
    base = identity(pair)
    check(set(pair['startup']) == set(STARTUP), 'unexpected startup set')
    base.update({key: pair['startup'][key]['sha256'] for key in STARTUP})
    base['translator'] = pair['resources']['translator']
    if version >= 6:
        # Include the entire local manifest rather than only the executable
        # payloads. JSON object order and formatting are not identity.
        base['manifest'] = digest(json.dumps(pair,sort_keys=True,separators=(',',':'),allow_nan=False))
    check(all(type(h) is str and re.fullmatch('[0-9a-f]{64}', h) for h in base.values()) and
          len(set(base.values())) == len(base), 'bad or repeated pair digest')
    return base


def digest(text):
    return hashlib.sha256(text.encode('utf8')).hexdigest()


def startup(rows):
    def one(mode):
        lines = rows[mode].splitlines()
        check(len(lines) == 1, 'unexpected startup stdout for '+mode)
        return decode(lines[0])

    exact(one('files'), dict(mode='files', pinned=9, payloads=18, device_calls=0))
    cold = one('cold')
    key = {k: number(cold[k]) for k in ('service', 'parent', 'epoch')}
    check(key['service'] != key['parent'], 'invalid PCI parent')
    sizes = {k: number(cold[k], 192, 1 << 28) for k in ('vram_mib', 'window_mib')}
    check(all(not n % 16 for n in sizes.values()), 'aperture granularity')
    bound = dict(key, cu=12, rb=number(one('queues')['rb'], 1, 15))

    def checkpoint(mode, phase):
        fw, ready = phase >= 2, phase == 3
        expected = dict(key, **sizes, mode='registry', boards=1, services_min=1, linked=True,
                        client_opens=0, selectors=0, phase=phase, startup=2*fw, boot=2*fw, mes=2*ready,
                        online=1, held=0, debug=1, ready=int(ready), cu=12*ready, rb=bound['rb']*ready)
        exact(one(mode), expected)

    checkpoint('cold', 1)
    exact(one('probe'), dict(key, mode='probe', phase=1, state=0, calls=2, firmware_writes=0))
    firmware = one('firmware')
    versions = {k: number(firmware[k], 1, 0xfffffffe) for k in ('driver_if', 'pmfw')}
    exact(firmware, dict(key, **versions, mode='firmware', ok=True, calls=439, failed_call=0,
                         last_selector=121, io_result=0, chunks=408, bytes=1620896, loads=17))
    checkpoint('firmware-ready', 2)
    # 'queues' is the two-bit engine mask, not a queue count.
    exact(one('scheduler'), dict(key, mode='scheduler', queues=3, packets=4, cursor=512,
                                 table_reads=264, uploads=367, upload_words=77469))
    checkpoint('queues', 3)
    last = 0
    for mode, count in (('fixed-x5', 8), ('repeat-x5', 260)):
        ring = one(mode)
        first = number(ring['first'], last+1)
        last = number(ring['last'], first+count-1)
        exact(ring, dict(bound, mode='direct-ib', ok=True, first=first, last=last, graphics=count//2,
                         compute=count//2, submits=count, waits=count, passed=count, words=count*4096,
                         phase=0, mismatch=4096, selector=6, io_result=0))
    checkpoint('stable', 3)
    checkpoint('final', 3)
    return bound, last


def observation(text, bound, previous):
    check(len(text.splitlines()) == 1, 'expected a single CP summary')
    row = decode(text)
    first = number(row['first'], previous)
    last = number(row['last'], first)
    counts = {k: number(row[k], 0, 16) for k in ('idle', 'busy', 'pending', 'longest')}
    idle, longest = counts['idle'], counts['longest']
    check(counts['busy']+counts['pending']+idle == 16 and 0 <= longest <= idle, 'idle coverage')
    # Each non-idle observation or ticket change can split a streak once.
    check(idle <= longest * (17-idle+last-first), 'impossible idle streaks')
    key = {k: bound[k] for k in ('service', 'parent', 'epoch')}
    exact(row, dict(key, **counts, mode='idle', first=first, last=last, samples=16, writes=0))
    return counts


def review(pair, record, stdout):
    version = record.get('schema')
    check(type(version) is int and version in ORDERS, 'unsupported session')
    order = ORDERS[version]
    routes = list(ROUTES)
    if version >= 4:
        routes.append(('volume', 'native-volume', 4, 0))
    if version >= 5:
        routes.append(('blit', 'metal-volume', 4, 0))
    if version >= 6:
        routes.extend(EDGE_ROUTES)
    if version >= 7:
        routes.extend(RELAY_ROUTES)
    check(set(stdout) == set(order), 'missing or unexpected log')
    expected_exits = dict.fromkeys(order, 0)
    exact(record, dict(schema=version, target=TARGET, system='macOS 26 x86_64', order=list(order),
                       hashes=hashes(pair,version), exit=expected_exits, stdout={k: digest(stdout[k]) for k in order}))
    exact(record['exit'], expected_exits)
    bound, last = startup(stdout)
    capture = dict(schema=2, system=record['system'], target=TARGET, hashes=identity(pair),
                   exit={name: record['exit'][name] for _, name, _, _ in routes})
    result = verify(pair, capture, stdout.__getitem__, previous=last, routes=routes)
    check(dict(result['binding'], epoch=result['epoch']) == bound, 'startup and rendering used different providers')
    # A consistent user-supplied transcript is not proof of physical execution.
    info = observation(stdout['idle'], bound, result['last_retired']) if version >= 4 else None
    return dict(consistent=True, stages=len(order), observation=info, direct_submissions=268, direct_words=268*4096,
                provider_routes=result['routes'], minimum_submissions=268+result['minimum_submissions'],
                last_retired=result['last_retired'], hardware_attested=False, probes_launched=False)


def inspect(pair, directory):
    check(directory.is_dir() and not directory.is_symlink(), 'invalid logs directory')
    record = decode(load(directory/'session.json'))
    version = record.get('schema')
    check(type(version) is int and version in ORDERS, 'unsupported session')
    order = ORDERS[version]
    check({p.name for p in directory.glob('*.stdout')} == {k+'.stdout' for k in order}, 'unexpected stdout files')
    return review(decode(load(pair)), record, {key: load(directory/(key+'.stdout')) for key in order})


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('pair', type=Path)
    parser.add_argument('directory', type=Path)
    args = parser.parse_args()
    try:
        print(json.dumps(inspect(args.pair, args.directory), indent=2))
    except (KeyError, ValueError, OSError, TypeError, RecursionError) as exc:
        parser.error('rejected session: '+str(exc))
