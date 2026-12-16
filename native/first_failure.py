"""Inspect an existing four-step firmware failure. No success manifest. Never invokes a probe or writes a success record."""
import argparse
import json
from pathlib import Path
from results import check as demand, load, decode, exact

# R300.2 X5Payloads.hpp, in upload order. No firmware bytes or device addresses.
SIZES=(2304,263168,263168,267008,17408,16896,135648,131072,104272,131072,66048,66048,
       2560,21104,66048,33280,8704,25088)
IO_ERROR, TIMEOUT=0xe00002ca,0xe00002d6
STAGES=('files','cold','probe','firmware')
MAX=(1<<64)-1

def uint(v,lo=0,hi=0xffffffff):
    demand(type(v) is int and lo<=v<=hi,'invalid counter')
    return v

def read(path):
    return decode(load(path))


def calls():
    rows=[]
    chunks=total=loads=0
    def op(name,selector,command=0,payload=0):
        rows.append((name,selector,command,payload,chunks,total,loads))
    for name,sel in [('hello',0),('layout',114),('query',121),('begin',121),('ring',101)]:
        op(name,sel)
    for i,size in enumerate(SIZES,1):
        for pos in range(0,size,4096):
            op('stage',104,0,i)
            chunks+=1
            total+=min(4096,size-pos)
        if i==1:
            op('load-toc',107,1)
            op('layout',114)
            op('setup-tmr',107,2)
        else:
            op('load-ip',105,i+1,i)
            loads+=1
    op('autoload',106,20)
    for name in ('smu-interface','smu-version','enable-imu'):
        op(name,100)
    op('layout',114)
    op('seal',121)
    demand((len(rows),chunks,total,loads)==(439,408,1620896,17),'wrong R300.2 profile')
    return rows

PLAN=calls()

def diagnose(f,s,identity,*,legacy=False):
    n=uint(f['calls'],1,439)
    failure=uint(f['failed_call'],0,439)
    demand(failure==n or (not failure and n==439),'call sequence')
    operation,selector,command,payload,chunks,total,loads=PLAN[n-1]
    io=uint(f['io_result'])
    driver=uint(f['driver_if'],0,0xfffffffe)
    pm=uint(f['pmfw'],0,0xfffffffe)
    demand(bool(driver)==(n>435) and bool(pm)==(n>436),'version coverage')
    exact(f,dict(identity,mode='firmware',ok=False,calls=n,failed_call=failure,last_selector=selector,
                 io_result=io,chunks=chunks,bytes=total,loads=loads,driver_if=driver,pmfw=pm))
    status=uint(s['psp_status'])
    known=status!=0
    if known:
        demand(io==IO_ERROR and 1<=command<=20 and identity['epoch']<=0x7fffff,'unbound PSP status')
    tmr={}
    if 'requested_bytes' in s:
        requested=uint(s['requested_bytes'])
        demand(not legacy and command==1 and io==0xe00002c7 and identity['epoch']<=0x7fffffff
               and requested!=64<<20 and not known, 'unbound TMR size')
        tmr['requested_bytes']=requested
    if tmr:
        reason='tmr-size'
    elif not failure:
        demand(not io,'finish cannot have a transport failure')
        operation,reason='finish','close-or-provider'
    elif known:
        reason='psp-rejection'
    elif io:
        reason='timeout' if io==TIMEOUT else 'io-error'
    else:
        reason=s['reason']
        demand(reason=='reply-size' or (reason=='validation' and operation!='stage'),'invalid local reason')
    context={} if legacy else dict(identity,calls=n)
    exact(s,dict(context,**tmr,mode='firmware-stop',operation=operation,reason=reason,psp_command=command,payload=payload,
                 chunks=chunks,loads=loads,io_result=io,status_known=known,psp_status=status,retry=False))
    # A four-step failure transcript is never a successful hardware session.
    return dict(**tmr,context_checked=not legacy,outcome='reported-failure',operation=operation,reason=reason,failed_call=failure or None,
                last_call=n,psp_command=command or None,payload=payload or None,
                known_status=hex(status) if known and not legacy else None,completed_chunks=chunks,completed_loads=loads,
                hardware_verified=False,successful_session=False,probes_launched=False)

def review(root,*,legacy=False):
    demand(root.is_dir() and not root.is_symlink(),'invalid log directory')
    root=root.resolve(strict=True)
    demand({p.name for p in root.glob('*.stdout')}=={s+'.stdout' for s in STAGES},'not a four-step failure')
    demand(not (root/'session.json').exists() and not (root/'session.json').is_symlink(),'unexpected completed session')
    run=read(root/'run.json')
    events=[dict(mode=name,exit=6 if name=='firmware' else 0) for name in STAGES]
    exact(run,dict(target='X5HP4NAG',system='macOS 26 x86_64',events=events))
    for actual,expected in zip(run['events'],events):
        demand(type(actual) is dict,'event type')
        exact(actual,expected)
    pre,cold,probe,fw=[read(root/(name+'.stdout')) for name in STAGES]
    exact(pre,dict(mode='files',pinned=9,payloads=18,device_calls=0))
    key={k:uint(cold[k],1,MAX-1) for k in ('service','parent','epoch')}
    demand(key['service']!=key['parent'],'invalid provider')
    size=uint(cold['vram_mib'],192,(1<<28)-16)
    window=uint(cold['window_mib'],192,1<<28)
    demand(size%16==window%16==0,'invalid aperture')
    exact(cold,dict(key,mode='registry',boards=1,services_min=1,linked=True,client_opens=0,selectors=0,
          phase=1,startup=0,boot=0,mes=0,online=1,held=0,debug=1,ready=0,cu=0,rb=0,
          vram_mib=size,window_mib=window))
    exact(probe,dict(key,mode='probe',phase=1,state=0,calls=2,firmware_writes=0))
    return diagnose(fw,read(root/'firmware.stderr'),key,legacy=legacy)

if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('logs',type=Path)
    cli.add_argument('--legacy',action='store_true',help='R300.2 logs without context, no trusted status')
    args=cli.parse_args()
    try:
        result=review(args.logs,legacy=args.legacy)
    except (KeyError,TypeError,ValueError,RecursionError,OSError,RuntimeError):
        cli.error('incomplete, unsupported or inconsistent firmware failure logs')
    print(json.dumps(result,indent=2))
