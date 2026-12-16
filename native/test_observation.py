"""Generated records for the expanded session schema. No system probes."""
import json
import sys
from pathlib import Path
import tempfile
from results import BACKEND, decode, check, load
from session import CURRENT, digest, review, inspect
from collect import collect
from test_session import example


def tests(runtime):
    pair = decode(load(runtime/'pair.json'))
    cap, logs = example(pair)
    cap['schema'] = 4
    cap['order'] = list(CURRENT)
    cap['exit'] = dict.fromkeys(CURRENT, 0)
    prior = decode(logs['precompiled'].splitlines()[-1])['retired']
    end = prior+4
    plane = dict(backend=BACKEND, service=1001, parent=1004, epoch=8, cu=12, rb=13,
                 start=0, submitted=end, retired=end, graphics=4, compute=0,
                 planes=4, payload=4437, preserved=61099)
    idle = dict(mode='idle', service=1001, parent=1004, epoch=8, first=end, last=end, samples=16,
                pending=0, busy=0, idle=16, longest=16, writes=0)
    rejected = 0

    def trial(p, i):
        for key, obj in [('native-volume', p), ('idle', i)]:
            logs[key] = json.dumps(obj)+'\n'
            cap['stdout'][key] = digest(logs[key])
        return review(pair, cap, logs)

    def bad(p, i):
        nonlocal rejected
        try:
            trial(p, i)
        except (ValueError, KeyError, TypeError):
            rejected += 1
        else:
            raise RuntimeError('invalid observation accepted')

    check(trial(plane, dict(idle, busy=16, idle=0, longest=0))['observation']['busy'] == 16,
          'busy observation lost')
    check(trial(plane, dict(idle, last=end+3, longest=4))['observation']['longest'] == 4,
          'separate streaks across tickets')
    for source in (plane, idle):
        for k in source:
            for alt in (None, False, 0.5, -1, 2**64):
                modified = {**source, k: alt}
                bad(modified, idle) if source is plane else bad(plane, modified)
            missing = {key: v for key, v in source.items() if key != k}
            bad(missing, idle) if source is plane else bad(plane, missing)
    for edit in [dict(first=end-1), dict(last=end-1), dict(longest=15), dict(idle=1),
                 dict(pending=16, idle=0), dict(samples=15), dict(service=1010),
                 dict(parent=1003), dict(epoch=7), dict(writes=1)]:
        bad(plane, dict(idle, **edit))
    for edit in [dict(planes=3), dict(payload=4436), dict(preserved=61100),
                 dict(backend='Windows Vulkan'), dict(retired=end-1), dict(compute=1)]:
        bad(dict(plane, **edit), idle)
    result = trial(plane, idle)
    check(result['stages'] == 20 and result['minimum_submissions'] == 670 and
          not result['hardware_attested'] and result['observation']['longest'] == 16, 'coverage')
    with tempfile.TemporaryDirectory(dir=runtime.parent) as d:
        root = Path(d)
        for mode in CURRENT:
            (root/(mode+'.stdout')).write_text(logs[mode], encoding='utf8', newline='\n')
        supplied = dict(system=cap['system'], target=cap['target'],
                        events=[dict(mode=k, exit=cap['exit'][k]) for k in CURRENT])
        (root/'run.json').write_text(json.dumps(supplied), encoding='utf8')
        converted, summary = collect(runtime, root)
        check(converted == cap and result == summary, 'collector')
        (root/'session.json').write_text(json.dumps(converted), encoding='utf8')
        check(inspect(runtime/'pair.json', root) == summary, 'offline observer')
    print('20-step fixtures only, rejected', rejected, 'inconsistent texture or idle records')


if __name__ == '__main__':
    tests(Path(sys.argv[1]).resolve())
