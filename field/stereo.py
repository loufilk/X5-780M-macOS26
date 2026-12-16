"""Local PCM16 calibration files. Does not play audio or access the microphone."""
import argparse
import array
import json
import math
from pathlib import Path
import sys
import wave

RATE=48000


def generate(path):
    with path.open('xb') as raw, wave.open(raw,'wb') as w:
        w.setparams((2,2,RATE,0,'NONE','not compressed'))
        data=array.array('h')
        for i in range(RATE*3):
            t=i%RATE
            ramp=max(0,min(1,(t-4800)/960,(43200-t)/960))
            def tone(freq,second):
                if i//RATE!=second:
                    return 0
                return round(2048*ramp*math.sin(math.tau*freq*t/RATE))
            data.extend((tone(700,1),tone(1300,2)))
        if sys.byteorder!='little':
            data.byteswap()
        w.writeframes(data.tobytes())


def load(path):
    with wave.open(str(path),'rb') as w:
        channels=w.getnchannels()
        if (channels not in (1,2) or w.getsampwidth()!=2 or w.getframerate()!=RATE
                or w.getcomptype()!='NONE' or not 3*RATE<=w.getnframes()<=12*RATE):
            raise ValueError('need 3 to 12 seconds of 48 kHz PCM16 mono or stereo')
        data=array.array('h')
        data.frombytes(w.readframes(w.getnframes()))
        if len(data)!=w.getnframes()*channels:
            raise ValueError('truncated PCM')
        if sys.byteorder!='little':
            data.byteswap()
        return [data[i::channels] for i in range(channels)]


def measure(ch):
    # Scan 50 ms blocks. Compare against the loudest contiguous tone window.
    n=RATE//20
    def db(x):
        return round(20*math.log10(max(1e-6,x/32768)),2)
    basis=[[complex(math.cos(math.tau*f*i/RATE),math.sin(math.tau*f*i/RATE))
            for i in range(n)] for f in (700,1300)]
    power=[]
    for off in range(0,len(ch)-n+1,n):
        block=ch[off:off+n]
        power.append([2*abs(sum(x*y for x,y in zip(block,b)))/n for b in basis])
    def peak(axis):
        strength,index=max((sum(x[axis] for x in power[i:i+12])/12,i)
                           for i in range(len(power)-11))
        return dict(dbfs=db(strength),window_ms=index*50 if strength>=1 else None)
    return dict(clipped=sum(abs(x)>=32767 for x in ch),peak_dbfs=db(max(map(abs,ch))),
                left=peak(0),right=peak(1))


def analyze(channels):
    rows=[measure(c) for c in channels]
    if any(c['clipped'] for c in rows):
        state='clipped'
    elif max(c['peak_dbfs'] for c in rows)<-70:
        state='silent'
    elif len(rows)==1:
        state='mono_both_tones' if min(rows[0][k]['dbfs'] for k in ('left','right'))>-60 else 'mono_incomplete'
    else:
        a,b=rows
        def dominant(x,k):
            other='right' if k=='left' else 'left'
            return x[k]['dbfs']>-60 and x[k]['dbfs']-x[other]['dbfs']>=12
        if dominant(a,'left') and dominant(b,'right'):
            state='separated'
        elif dominant(b,'left') and dominant(a,'right'):
            state='swapped'
        else:
            state='mixed_or_missing'
    return dict(channels=rows,observation=state)


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('mode',choices=['generate','analyze'])
    cli.add_argument('path',type=Path)
    a=cli.parse_args()
    if a.mode=='generate':
        generate(a.path)
    else:
        print(json.dumps(analyze(load(a.path)),indent=2))
