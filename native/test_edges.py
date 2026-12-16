"""Generated session fixtures only. No macOS probe is executed."""
import json
from pathlib import Path
import sys
import tempfile
from collect import collect, fingerprint
from edge_oracle import digests
from results import BACKEND, TARGET, check, decode, load
from session import V6, hashes, digest, inspect, review
from test_session import example


def encode(*rows):
    return ''.join(json.dumps(r, separators=(',', ':'))+'\n' for r in rows)


def example6(pair):
    record, logs = example(pair)
    record.update(schema=6, hashes=hashes(pair,6), order=list(V6), exit=dict.fromkeys(V6, 0))
    end = decode(logs['precompiled'].splitlines()[-1])['retired']
    identity = dict(service=1001, parent=1004, epoch=8)

    def advance(g,c):
        nonlocal end
        end += g+c
        return dict(identity, cu=12, rb=13, start=0, submitted=end, retired=end, graphics=g, compute=c)

    def metal(n):
        return dict(advance(n,0), target=TARGET, paired_radv=True, verified_buffers=n, plugin_submissions=n,
                    refusals=0, precompiled=False)

    logs['native-volume'] = encode(dict(advance(4,0), backend=BACKEND, planes=4, payload=4437, preserved=61099))
    logs['metal-volume'] = encode(dict(target=TARGET, metal_planes=4, payload=4437, preserved=61099), metal(4))
    extra = dict(positions=9641, grid_sha256=list(digests()))
    for mode,g,c in [('edges-graphics',6,0),('edges-compute',0,6)]:
        logs[mode] = encode(dict(advance(g,c), **extra, backend=BACKEND, edge_grids=6,
                                 dispatches=24, checked_bytes=3326976, dedicated=bool(c)))
    logs['metal-edges'] = encode(dict(extra, metal_3d_grids=6, checked_bytes=556032), metal(6))
    logs['idle'] = encode(dict(identity, mode='idle', first=end, last=end, samples=16, idle=16, busy=0,
                               pending=0, longest=16, writes=0))
    record['stdout'] = {name:digest(logs[name]) for name in V6}
    return record, logs


def mutations(pair,record,logs):
    # Recompute the outer text hash after every change. This exercises
    # semantic checks, not just the integrity of the surrounding file.
    invalid = 0
    def reject(mode,text):
        nonlocal invalid
        changed=dict(record,stdout={**record['stdout'],mode:digest(text)})
        try:
            review(pair,changed,{**logs,mode:text})
        except (ValueError,KeyError,TypeError):
            invalid+=1
        else:
            raise RuntimeError('accepted invalid record '+mode)
    changed_bits = 0
    for mode in ('edges-graphics','edges-compute','metal-edges'):
        rows = [decode(line) for line in logs[mode].splitlines()]
        hashes = rows[0]['grid_sha256']
        for i,h in enumerate(hashes):
            for bit in range(256):
                hashes[i] = f'{int(h,16)^(1<<bit):064x}'
                reject(mode,encode(*rows))
                changed_bits+=1
            hashes[i]=h
            for j in range(i+1,6):
                hashes[i],hashes[j]=hashes[j],hashes[i]
                reject(mode,encode(*rows))
                hashes[i],hashes[j]=hashes[j],hashes[i]
        for bad in ([],hashes[:-1],hashes+hashes[:1],hashes[::-1],None,hashes[0],['a'*64]*6):
            rows[0]['grid_sha256']=bad
            reject(mode,encode(*rows))
        rows[0]['grid_sha256']=hashes
        for row in rows:
            for key,value in tuple(row.items()):
                for wrong in (None,[],(not value) if type(value) is bool else False):
                    row[key]=wrong
                    reject(mode,encode(*rows))
                row[key]=value
            reject(mode,encode(*rows).replace('{','{"extra":1,',1))
        for key in ('service','parent','epoch','rb','cu','retired','submitted'):
            rows[-1][key]+=1
            reject(mode,encode(*rows))
            rows[-1][key]-=1
        rows[-1]['graphics'],rows[-1]['compute']=rows[-1]['compute'],rows[-1]['graphics']
        reject(mode,encode(*rows))
    check(changed_bits==4608 and invalid>4800,'V6 invalid coverage')
    print('4608 altered digest bits and',invalid-changed_bits,'other edge transcript faults refused')


def test(runtime):
    pair = decode(load(runtime/'pair.json'))
    record, logs = example6(pair)
    result = review(pair,record,logs)
    mutations(pair,record,logs)
    check(result['stages']==24 and result['provider_routes']==12 and result['minimum_submissions']==692 and
          not result['hardware_attested'] and not result['probes_launched'],'V6 totals')
    with tempfile.TemporaryDirectory(dir=runtime.parent) as temp:
        root = Path(temp)
        for name,text in logs.items():
            (root/(name+'.stdout')).write_bytes(text.encode())
        run = dict(system=record['system'],target=TARGET,events=[dict(mode=k, exit=0) for k in V6])
        (root/'run.json').write_text(json.dumps(run),encoding='utf8')
        check(collect(runtime,root)==(record,result),'V6 collector')
        short=root/'legacy'
        short.write_bytes(b'--metal-edges metal_3d_grids')
        try:
            fingerprint(root,short.name,(b'--metal-edges',b'metal_3d_grids',b'grid_sha256'))
        except ValueError:
            pass
        else:
            raise RuntimeError('old probe accepted')
        altered=json.loads(json.dumps(pair))
        check(hashes(dict(reversed(list(pair.items()))),6)==record['hashes'],'manifest order')
        for field in ('edge','edge_source','table','comp','vert','frag'):
            altered['translation'][field]='1'*64
            try:
                review(altered,record,logs)
            except ValueError:
                pass
            else:
                raise RuntimeError('changed translation accepted')
            altered['translation'][field]=pair['translation'][field]
        print('Six alternate shader identities and an older executable refused')
        (root/'session.json').write_text(json.dumps(record),encoding='utf8')
        check(inspect(runtime/'pair.json',root)==result,'V6 replay')
    print('24-step generated fixture, 12 routes, 692 minimum submissions, hardware=false')


if __name__ == '__main__':
    test(Path(sys.argv[1]).resolve())
