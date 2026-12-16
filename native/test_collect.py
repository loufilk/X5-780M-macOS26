"""Exercise the local collector with ephemeral synthetic logs and a real cross-linked runtime."""
from copy import deepcopy
import json
from pathlib import Path
import sys
import tempfile
from collect import FILES, collect, dependencies, fingerprint, runtime_hashes
from results import check, decode, load
from session import ORDER, inspect
from test_session import example


def test(runtime):
    pair = decode(load(runtime/'pair.json'))
    cap, logs = example(pair)
    run = dict(target=cap['target'], system=cap['system'],
               events=[dict(mode=k, exit=cap['exit'][k]) for k in ORDER])
    n = 0

    def refuse(fn):
        nonlocal n
        try:
            fn()
        except (ValueError, OSError):
            n += 1
        else:
            raise RuntimeError('unexpected acceptance')

    with tempfile.TemporaryDirectory(dir=runtime.parent) as d:
        directory = Path(d)
        status = directory/'run.json'
        status.write_text(json.dumps(run), encoding='utf8')
        for k, text in logs.items():
            (directory/(k+'.stdout')).write_text(text, encoding='utf8', newline='\n')
        record, ok = collect(runtime, directory)
        check(record == cap and not ok['hardware_attested'], 'collection changed values')
        (directory/'session.json').write_text(json.dumps(record), encoding='utf8')
        check(inspect(runtime/'pair.json', directory) == ok, 'replay mismatch')
        for k, name in FILES.items():
            # Compare a different real image without modifying the staged files.
            save = FILES[k]
            try:
                FILES[k] = FILES['driver' if k != 'driver' else 'plugin']
                refuse(lambda: runtime_hashes(runtime, pair))
            finally:
                FILES[k] = save
        # Exercise support files independently in a scratch tree. Never modify
        # a real runtime, not even for the missing-loader and redirection cases.
        support = dependencies(pair)
        for name, wanted in support.items():
            check(fingerprint(runtime, name) == wanted, 'support file mismatch')
            other = directory/name
            other.parent.mkdir(parents=True, exist_ok=True)
            other.write_bytes(b'')
            refuse(lambda: fingerprint(directory, name))
            other.write_bytes(b'changed')
            check(fingerprint(directory, name) != wanted, 'corrupted dependency survived')
        for field, key in [('driver', 'manifest'), ('resources', 'translator'), ('resources', 'archive'),
                           ('resources', 'lookups')]:
            corrupt = deepcopy(pair)
            corrupt[field][key] = None
            refuse(lambda: runtime_hashes(runtime, corrupt))
        refuse(lambda: fingerprint(directory, '../invalid'))
        for i in range(len(ORDER)):
            v = deepcopy(run)
            v['events'][i]['exit'] = False
            status.write_text(json.dumps(v), encoding='utf8')
            refuse(lambda: collect(runtime, directory))
        status.write_text(json.dumps(run), encoding='utf8')
        (directory/'unrelated.stdout').write_text('bad', encoding='utf8')
        refuse(lambda: collect(runtime, directory))
        (directory/'unrelated.stdout').unlink()
        (directory/'probe.stdout').write_bytes(b' ' * 65537)
        refuse(lambda: inspect(runtime/'pair.json', directory))
    print('Synthetic collector checked', len(FILES)+len(support), 'runtime files and rejected', n, 'invalid inputs')


if __name__ == '__main__':
    test(Path(sys.argv[1]).resolve())
