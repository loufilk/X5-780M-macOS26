"""Synthetic records only. Does not run a macOS probe or submit any GPU work."""
from pathlib import Path
import json
import sys
import tempfile
from collect import collect, runtime_hashes
from edge_oracle import digests, uniform_digests
from results import BACKEND, TARGET, check, decode, load
from session import V7, digest, hashes, inspect, review
from test_edges import example6, encode


def example7(pair):
    record, logs = example6(pair)
    record.update(schema=7, hashes=hashes(pair,7), order=list(V7), exit=dict.fromkeys(V7,0))
    end = decode(logs['metal-edges'].splitlines()[-1])['retired']
    key = dict(service=1001, parent=1004, epoch=8)
    for producer in ('graphics','compute'):
        end += 12
        logs[producer+'-first'] = encode(dict(key, backend=BACKEND, cu=12, rb=13, start=0,
            submitted=end, retired=end, graphics=6, compute=6, producer=producer, edge_grids=6,
            indirect=24, producer_records=48, positions=9641, checked_bytes=3326976, grid_sha256=list(digests())))
    end += 6
    logs['metal-relay'] = encode(dict(metal_indirect=6, positions=5079, checked_bytes=788928,
        producer_records=48, grid_sha256=list(uniform_digests())), dict(key, cu=12, rb=13, start=0, submitted=end,
        retired=end, graphics=6, compute=0, target=TARGET, paired_radv=True, verified_buffers=6,
        plugin_submissions=6, refusals=0, precompiled=False))
    logs['idle'] = encode(dict(key, mode='idle', first=end, last=end, samples=16, idle=16, busy=0,
                               pending=0, longest=16, writes=0))
    record['stdout'] = {k:digest(logs[k]) for k in V7}
    return record,logs


def mutations(pair,record,logs):
    rejected=bits=0
    def refuse(name,text):
        nonlocal rejected
        # Replace the outer hash too so this tests payload semantics.
        changed=dict(record,stdout={**record['stdout'],name:digest(text)})
        try:
            review(pair,changed,{**logs,name:text})
        except (ValueError,KeyError,TypeError):
            rejected+=1
        else:
            raise RuntimeError('accepted wrong relay '+name)
    for name in ('graphics-first','compute-first','metal-relay'):
        rows=[decode(s) for s in logs[name].splitlines()]
        refuse(name,logs['compute-first' if name=='graphics-first' else 'graphics-first'])
        refuse(name,logs[name]+logs[name])
        h=rows[0]['grid_sha256']
        for i,value in enumerate(h):
            for bit in range(256):
                h[i]=f'{int(value,16)^(1<<bit):064x}'
                refuse(name,encode(*rows))
                bits+=1
            h[i]=value
        for alternate in ([],h[::-1],h+h[:1],h[:-1],list(digests() if name=='metal-relay' else uniform_digests())):
            rows[0]['grid_sha256']=alternate
            refuse(name,encode(*rows))
        rows[0]['grid_sha256']=h
        for row in rows:
            for key,value in tuple(row.items()):
                for wrong in (None,[],not value,value+1 if type(value) is int else ''):
                    row[key]=wrong
                    refuse(name,encode(*rows))
                row[key]=value
            refuse(name,encode(*rows).replace('{','{"extra":1,',1))
        for field in ('graphics','compute'):
            if rows[-1][field]:
                rows[-1][field]-=1
                refuse(name,encode(*rows))
                rows[-1][field]+=1
        if name!='metal-relay':
            rows[0]['producer']='compute' if name=='graphics-first' else 'graphics'
            refuse(name,encode(*rows))
    check(bits==4608 and rejected>4800,'relay coverage')
    print(bits,'relay digest bit changes and',rejected-bits,'other invalid records refused')


def test(runtime):
    pair=decode(load(runtime/'pair.json'))
    record,logs=example7(pair)
    result=review(pair,record,logs)
    check(result['stages']==27 and result['provider_routes']==15 and result['minimum_submissions']==722 and
          not result['hardware_attested'] and not result['probes_launched'],'V7 totals')
    mutations(pair,record,logs)
    with tempfile.TemporaryDirectory(dir=runtime.parent) as d:
        root=Path(d)
        for key,text in logs.items():
            (root/(key+'.stdout')).write_bytes(text.encode())
        run=dict(system=record['system'],target=TARGET,events=[dict(mode=k,exit=0) for k in V7])
        (root/'run.json').write_text(json.dumps(run),encoding='utf8')
        check(collect(runtime,root)==(record,result),'collection')
        (root/'session.json').write_text(json.dumps(record),encoding='utf8')
        check(inspect(runtime/'pair.json',root)==result,'offline audit')
    print('27-step generated fixture, 15 routes, 722 minimum submissions, hardware=false')

if __name__=='__main__':
    rt=Path(sys.argv[1]).resolve(strict=True)
    test(rt)
    if len(sys.argv)==3:
        old=Path(sys.argv[2]).resolve(strict=True)
        pair=decode(load(old/'pair.json'))
        runtime_hashes(old,pair,6)
        try:
            runtime_hashes(old,pair,7)
        except ValueError as reason:
            check('missing required command' in str(reason),'unexpected refusal')
        else:
            raise RuntimeError('older runtime accepted')
        print('Previous V6 runtime cannot satisfy V7')
