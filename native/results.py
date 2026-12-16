"""Offline consistency check for ordered macOS probe logs. Never executes a probe.
The pair manifest and logs must come from a trusted operator. No hardware attestation.
"""
import argparse
import json
from pathlib import Path
import re

TARGET = 'X5HP4NAG'
BACKEND = 'Darwin RADV'
# All commands are separate processes. A fresh client's start can be zero,
# even when other clients have already advanced the global submission sequence.
ROUTES = [
    ('queue', 'native-submit', 2, 0),
    ('queue', 'dual-queue', 1, 1),
    ('queue', 'dual-soak', 129, 129),
    ('render', 'native-render', 35, 0),
    ('render', 'native-compute', 32, 3),
    ('probe', 'native', 33, 0),
    ('probe', 'precompiled', 33, 0),
]
EDGE_ROUTES = (('edge', 'edges-graphics', 6, 0),
               ('edge', 'edges-compute', 0, 6),
               ('metal-edge', 'metal-edges', 6, 0))
RELAY_ROUTES = (('relay', 'graphics-first', 6, 6),
                ('relay', 'compute-first', 6, 6),
                ('metal-relay', 'metal-relay', 6, 0))
BINDING = ('service', 'parent', 'cu', 'rb')
COUNTERS = BINDING + ('epoch', 'start', 'submitted', 'retired', 'graphics', 'compute')
PIXELS = 16 * 256 * 144


def check(ok, reason):
    if not ok:
        raise ValueError(reason)


def unique(pairs):
    fields = {}
    for key, value in pairs:
        check(key not in fields, 'duplicate field')
        fields[key] = value
    return fields


def decode(line):
    value = json.loads(line, object_pairs_hook=unique)
    check(type(value) is dict, 'object required')
    return value


def load(path):
    check(path.is_file() and not path.is_symlink(), 'missing or linked input')
    with path.open('rb') as f:
        data = f.read(65537)
    check(len(data) <= 65536, 'oversized input')
    return data.decode('utf-8')


def exact(row, spec):
    check(row.keys() == spec.keys() and all(type(row[k]) is type(v) and row[k] == v
          for k, v in spec.items()), 'unexpected output fields, types or values')


def identity(pair):
    result = {name: pair[name]['sha256'] for name in ('driver', 'plugin', 'queue', 'render', 'probe')}
    result['metallib'] = pair['msl']['library']
    check(all(type(h) is str and re.fullmatch('[a-f0-9]{64}', h) for h in result.values()), 'pair digests')
    check(pair['queue']['icd'] == pair['render']['icd'] == result['driver'], 'provider pair')
    return result


def verify(pair, capture, stdout, previous=0, routes=ROUTES):
    exact(capture, dict(schema=2, target=TARGET, system='macOS 26 x86_64',
                        hashes=identity(pair), exit={mode: 0 for _, mode, _, _ in routes}))
    exact(capture['exit'], {mode: 0 for _, mode, _, _ in routes})
    check(type(previous) is int and 0 <= previous < 2**64-1, 'invalid previous ticket')
    epoch = operations = 0
    bound = None
    for role, mode, gfx, comp in routes:
        rows = [decode(line) for line in stdout(mode).splitlines()]
        check(len(rows) == {'probe': 4, 'blit': 2, 'metal-edge': 2, 'metal-relay': 2}.get(role, 1), 'incomplete or extra output for '+mode)
        summary = rows[-1]
        counters = {k: summary[k] for k in COUNTERS}
        check(all(type(v) is int and 0 <= v < 2**64 for v in counters.values()), 'invalid uint64')
        current = {k: counters[k] for k in BINDING}
        check(0 < current['service'] < 2**64-1 and 0 < current['parent'] < 2**64-1 and
              current['service'] != current['parent'] and current['cu']==12 and 1 <= current['rb'] <= 15,
              'invalid board binding')
        bound = bound or current
        check(bound == current,'mixed device binding')
        epoch = epoch or counters['epoch']
        start, end = counters['start'], counters['submitted']
        dg, dc = counters['graphics'], counters['compute']
        check(0 < epoch < 2**64-1 and end < 2**64-1 and counters['epoch'] == epoch, 'startup epoch changed')
        check(not start or start >= previous, 'stale starting sequence')
        check(end == counters['retired'] and end >= max(start, previous) + dg + dc,
              'lost, stale or incomplete submission')
        check(dg >= gfx and dc >= comp and (comp or not dc), 'wrong queue')
        if role == 'queue':
            exact(summary, dict(counters, backend=BACKEND, words=(gfx+comp)*8192))
        elif role == 'volume':
            exact(summary, dict(counters, backend=BACKEND, planes=4, payload=4437, preserved=61099))
        elif role == 'blit':
            exact(rows[0], dict(target=TARGET, metal_planes=4, payload=4437, preserved=61099))
            count = summary['plugin_submissions']
            check(type(count) is int and 4 <= count <= dg, 'invalid blit submission count')
            exact(summary, dict(counters, target=TARGET, paired_radv=True, verified_buffers=4,
                                plugin_submissions=count, refusals=0, precompiled=False))
        elif role in ('edge', 'metal-edge'):
            from edge_oracle import CANONICAL, digests
            evidence = dict(positions=9641, grid_sha256=list(digests()))
            check(bool(dg) == bool(gfx) and bool(dc) == bool(comp), 'edge engine mix')
            if role == 'edge':
                exact(summary, dict(counters, **evidence, backend=BACKEND, dedicated=bool(comp),
                                    edge_grids=6, dispatches=24, checked_bytes=3326976))
            else:
                exact(rows[0], dict(evidence, metal_3d_grids=6, checked_bytes=6*CANONICAL))
                accepted = summary['plugin_submissions']
                check(type(accepted) is int and 6 <= accepted <= dg, 'invalid Metal edge submission count')
                exact(summary, dict(counters, target=TARGET, paired_radv=True, verified_buffers=6,
                                    plugin_submissions=accepted, refusals=0, precompiled=False))
        elif role == 'relay':
            from edge_oracle import digests
            producer = {'graphics-first':'graphics', 'compute-first':'compute'}[mode]
            exact(summary, dict(counters, backend=BACKEND, edge_grids=6, producer=producer,
                                indirect=24, producer_records=48, positions=9641, checked_bytes=3326976,
                                grid_sha256=list(digests())))
        elif role == 'metal-relay':
            from edge_oracle import uniform_digests
            exact(rows[0], dict(metal_indirect=6, positions=5079, producer_records=48,
                                checked_bytes=788928, grid_sha256=list(uniform_digests())))
            accepted = summary['plugin_submissions']
            check(type(accepted) is int and 6 <= accepted <= dg, 'invalid Metal indirect submission count')
            exact(summary, dict(counters, target=TARGET, paired_radv=True, verified_buffers=6,
                                plugin_submissions=accepted, refusals=0, precompiled=False))
        elif role == 'render':
            exact(summary, dict(counters, backend=BACKEND, dedicated=bool(comp), submissions=35,
                                draw_pixels=PIXELS, clear_pixels=PIXELS, compute_records=3*8192, cache_imports=1, raster_pixels=240687, guard_bytes=1196032, roundtrip_pixels=1179648))
        elif role == 'probe':
            width = rows[0]['metal_simd']
            check(type(width) is int and width in (32, 64), 'invalid Metal thread width')
            exact(rows[0], dict(metal_compute=8192, metal_simd=width))
            exact(rows[1], dict(target=TARGET, metal_clear_blit=16, pixels_checked=PIXELS, guard_bytes=598016, roundtrip_pixels=589824))
            exact(rows[2], dict(target=TARGET, metal_draw=16, pixels_checked=PIXELS, raster_pixels=240687, guard_bytes=598016, roundtrip_pixels=589824))
            accepted = summary['plugin_submissions']
            check(type(accepted) is int and 33 <= accepted <= dg, 'invalid NVMTL submit tally')
            exact(summary, dict(counters, target=TARGET, paired_radv=True, verified_buffers=33,
                                plugin_submissions=accepted, refusals=0,
                                precompiled=mode == 'precompiled'))
        else:
            raise ValueError("unknown probe role")
        previous = end
        operations += gfx+comp
    return dict(consistent=True, binding=bound, epoch=epoch, routes=len(routes), minimum_submissions=operations,
                last_retired=previous, hardware_attested=False, probes_launched=False)


def main():
    p = argparse.ArgumentParser(description=__doc__)
    p.add_argument('pair', type=Path)
    p.add_argument('logs', type=Path)
    args = p.parse_args()
    try:
        result = verify(decode(load(args.pair)), decode(load(args.logs/'capture.json')),
                        lambda mode: load(args.logs/(mode+'.stdout')))
    except (KeyError, ValueError, OSError, RecursionError, TypeError) as exc:
        p.error('rejected logs: '+str(exc))
    print(json.dumps(result, indent=2))


if __name__ == '__main__':
    main()
