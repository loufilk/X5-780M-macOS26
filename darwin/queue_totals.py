"""Audit the three disjoint mock suites. Never count the CPU model or Windows runs twice."""
from copy import deepcopy
import json
from pathlib import Path
import sys

EXPECTED = (
    {'single':(2,0), 'dual':(129,129), 'render':(35,0), 'dedicated':(32,3)},
    {'common':(6,0), 'dedicated':(0,6)},
    {'graphics':(6,6), 'compute':(6,6)}
)

def require(value):
    if not value:
        raise ValueError('inconsistent mock queue accounting')

def totals(mock):
    require(mock['hardware'] is False)
    counts = dict(graphics=0, compute=0, ibs=0, user_fences=0, pages=0)
    suites = (mock['routes'], mock['edges']['results'], mock['relay']['results'])
    for index,(parts,plan) in enumerate(zip(suites,EXPECTED)):
        require(set(parts)==set(plan))
        for name,(g,c) in plan.items():
            row=parts[name]
            require(all(type(v) is int and 0<=v<2**32 for v in row.values()))
            require((row['graphics'],row['compute'])==(g,c))
            require(row['user_fences']==g+c and row['ibs']==2*(g+c) and row['pages']>=row['ibs'])
            require(row['waits']>0 and row['maps']>0 and row['writes']==622)
            for k in counts:
                counts[k]+=row[k]
        if index==0:
            for k in (*counts,'maps','waits'):
                require(type(mock['totals'][k]) is int and
                        mock['totals'][k]==sum(row[k] for row in parts.values()))
        else:
            report=mock['edges' if index==1 else 'relay']
            require(report['untouched'] is True and report['hardware'] is False)
            require(type(report['submits']) is int and report['submits']==sum(g+c for g,c in plan.values()))
    require(counts['graphics']+counts['compute']==counts['user_fences']==366 and counts['ibs']==732)
    return dict(counts,submissions=counts['user_fences'],hardware=False)

def test(mock):
    checked=0
    def reject(changed):
        nonlocal checked
        try:
            totals(changed)
        except (KeyError,ValueError,TypeError):
            checked+=1
        else:
            raise AssertionError('accepted changed queue summary')
    original=totals(mock)
    for key in ('routes','edges','relay'):
        def parts(data):
            return data[key] if key=='routes' else data[key]['results']
        for name in parts(mock):
            for field in ('graphics','compute','user_fences','ibs','pages','waits','maps','writes'):
                for bad in (False,-1,None):
                    changed=deepcopy(mock)
                    parts(changed)[name][field]=bad
                    reject(changed)
            for field in ('graphics','compute','user_fences','ibs'):
                changed=deepcopy(mock)
                parts(changed)[name][field]+=1
                reject(changed)
            changed=deepcopy(mock)
            del parts(changed)[name]
            reject(changed)
        changed=deepcopy(mock)
        parts(changed)['duplicate']=next(iter(parts(changed).values()))
        reject(changed)
        changed=deepcopy(mock)
        (changed if key=='routes' else changed[key])['hardware']=True
        reject(changed)
    for field in mock['totals']:
        changed=deepcopy(mock)
        changed['totals'][field]+=1
        reject(changed)
    require(checked==245 and totals(mock)==original)
    return checked

def audit(report):
    require(report['macos_executed'] is False)
    mock=report['mock']
    result=totals(mock)
    require(json.dumps(result,sort_keys=True)==json.dumps(mock['combined'],sort_keys=True))
    require(type(mock['accounting_rejections']) is int and mock['accounting_rejections']==test(mock))
    return result

if __name__=='__main__':
    report=json.loads(Path(sys.argv[1]).read_bytes())
    print(json.dumps(audit(report),indent=2))
