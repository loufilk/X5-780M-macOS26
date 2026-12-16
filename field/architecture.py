"""Offline Mach-O compatibility inventory. No code execution, login or file changes."""
import argparse
import json
from pathlib import Path
from struct import unpack

THIN={b'\xcf\xfa\xed\xfe':('<',32),b'\xce\xfa\xed\xfe':('<',28),
      b'\xfe\xed\xfa\xcf':('>',32),b'\xfe\xed\xfa\xce':('>',28)}
FAT={b'\xca\xfe\xba\xbe':('>',20),b'\xca\xfe\xba\xbf':('>',32),
     b'\xbe\xba\xfe\xca':('<',20),b'\xbf\xba\xfe\xca':('<',32)}
X86=0x01000007
ARM=0x0100000c


def check(ok,reason):
    if not ok:
        raise ValueError(reason)


def window(f,offset,n):
    f.seek(offset)
    data=f.read(n)
    check(len(data)==n,'short file')
    return data


def thin(f,off,size,expected=None):
    magic=window(f,off,4)
    check(magic in THIN,'not Mach-O')
    endian,length=THIN[magic]
    check(size>=length,'short Mach-O header')
    cpu,sub,kind,count,total=unpack(endian+'5I',window(f,off+4,20))
    if expected:
        check((cpu,sub)==expected,'architecture table mismatch')
    check((length==32)==bool(cpu&0x01000000),'architecture width mismatch')
    check(count<=32768 and 8*count<=total<=min(size-length,16777216),'command size')
    pos=off+length
    end=pos+total
    targets=[]
    for _ in range(count):
        check(pos+8<=end,'truncated command')
        cmd,n=unpack(endian+'2I',window(f,pos,8))
        check(n>=8 and n%(8 if length==32 else 4)==0 and pos+n<=end,'invalid command')
        if cmd==0x32:
            check(n>=24,'short build version')
            platform,minimum,_,tools=unpack(endian+'4I',window(f,pos+8,16))
            check(n==24+tools*8,'invalid tools count')
            targets.append((platform,minimum))
        elif cmd in (0x24,0x25,0x2f,0x30):
            check(n==16,'bad legacy version')
            minimum,=unpack(endian+'I',window(f,pos+8,4))
            targets.append(({0x24:1,0x25:2,0x2f:3,0x30:4}[cmd],minimum))
        pos+=n
    check(pos==end and len(set(targets))<=1,'conflicting target or trailing commands')
    platform,minimum=targets[0] if targets else (0,0)
    sub&=0xffffff
    arch={X86:'x86_64',ARM:'arm64',7:'i386',12:'arm'}.get(cpu,'other')
    if cpu==ARM and sub==2:
        arch='arm64e'
    if cpu==X86 and sub==8:
        arch='x86_64h'
    if cpu!=X86:
        state='no_x86_64'
    elif sub not in (3,8) or kind not in (2,6,8):
        state='inspect_kind_or_subtype'
    elif not platform or not minimum:
        state='unknown_target'
    elif platform not in (1,6):
        state='wrong_platform'
    elif minimum>0x1a0000:
        state='check_newer_system'
    elif sub==8 or platform==6:
        state='check_cpu_or_catalyst'
    else:
        state='intel_candidate'
    return dict(arch=arch,kind=kind,platform=platform,
                minimum=[minimum>>16,(minimum>>8)&255,minimum&255],assessment=state)


def inspect(path):
    check(path.is_file() and not path.is_symlink(),'need a regular file')
    size=path.stat().st_size
    with path.open('rb') as f:
        magic=window(f,0,4)
        if magic not in FAT:
            return [thin(f,0,size)]
        endian,stride=FAT[magic]
        count,=unpack(endian+'I',window(f,4,4))
        check(0<count<=32 and size>=8+count*stride,'architecture count')
        slices=[]
        ranges=[]
        cpus=set()
        for i in range(count):
            row=unpack(endian+('IIQQII' if stride==32 else '5I'),window(f,8+i*stride,stride))
            cpu,sub,off,n,align=row[:5]
            check(stride==20 or not row[5],'reserved field')
            check(align<32 and not off%(1<<align) and off>=8+count*stride and
                  28<=n<=size-off,'slice bounds')
            check(all(off+n<=a or off>=b for a,b in ranges),'overlapping slices')
            key=(cpu,sub&0xffffff)
            check(key not in cpus,'duplicate architecture')
            cpus.add(key)
            ranges.append((off,off+n))
            slices.append(thin(f,off,n,(cpu,sub)))
        return slices


def inventory(root):
    if root.is_file():
        return {root.name:inspect(root)}
    check(root.is_dir() and not root.is_symlink(),'missing app or directory')
    result={}
    for path in sorted(root.rglob('*')):
        if path.is_symlink() or not path.is_file() or path.stat().st_size<4:
            continue
        with path.open('rb') as f:
            magic=f.read(4)
        if magic not in THIN and magic not in FAT:
            continue
        # Java class files share CAFEBABE but are not universal slices.
        if path.suffix=='.class' and magic==b'\xca\xfe\xba\xbe':
            continue
        try:
            rows=inspect(path)
        except ValueError as ex:
            rows=[dict(assessment='malformed',reason=str(ex))]
        result[path.relative_to(root).as_posix()]=rows
    check(bool(result),'no Mach-O files found')
    return result


if __name__=='__main__':
    cli=argparse.ArgumentParser(description=__doc__)
    cli.add_argument('root',type=Path)
    data=inventory(cli.parse_args().root)
    print(json.dumps(data,indent=2))
    raise SystemExit(0 if all(any(x['assessment']=='intel_candidate' for x in rows)
                              for rows in data.values()) else 2)
