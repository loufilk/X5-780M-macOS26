from architecture import inspect, inventory, ARM, X86, Path
from tempfile import TemporaryDirectory
from struct import pack


def thin(cpu=X86,sub=3,platform=1,minimum=26<<16):
    return pack('<14I',0xfeedfacf,cpu,sub,2,1,24,0,0,0x32,24,platform,minimum,0,0)


def main():
    with TemporaryDirectory() as folder:
        root=Path(folder)
        p=root/'test'
        def state(data):
            p.write_bytes(data)
            return inspect(p)
        def reject(data):
            try:
                state(data)
            except ValueError:
                return
            raise AssertionError('bad object accepted')
        a=thin()
        b=thin(ARM,0)
        assert state(a)[0]['assessment']=='intel_candidate'
        assert state(b)[0]['assessment']=='no_x86_64'
        assert state(thin(ARM,2))[0]['arch']=='arm64e'
        assert state(thin(sub=8))[0]['arch']=='x86_64h'
        assert state(thin(platform=7))[0]['assessment']=='wrong_platform'
        assert state(thin(platform=6))[0]['assessment']=='check_cpu_or_catalyst'
        assert state(thin(minimum=27<<16))[0]['assessment']=='check_newer_system'
        legacy=pack('<12I',0xfeedfacf,X86,3,2,1,16,0,0,0x24,16,0xa0f00,0)
        assert state(legacy)[0]['minimum']==[10,15,0]
        for endian in ('>','<'):
            for wide in (0,1):
                start=72 if wide else 48
                def entry(c,s,off):
                    return pack(endian+'IIQQII',c,s,off,56,3,0) if wide else pack(endian+'5I',c,s,off,56,3)
                header=pack(endian+'II',0xcafebabe+wide,2)
                first=entry(X86,3,start)
                second=entry(ARM,0,start+56)
                full=header+first+second+a+b
                assert len(state(full))==2
                for n in range(len(full)):
                    reject(full[:n])
                reject(header+first+entry(ARM,0,start)+a+b)
                reject(header+first+entry(X86,3,start+56)+a+a)
                reject(header+first+second+b+a)
        reject(a[:-4]+pack('<I',1))
        reject(a[:36]+pack('<I',0)+a[40:])
        state(a)
        arm=root/'Contents'/'PlugIns'/'helper'
        arm.parent.mkdir(parents=True)
        arm.write_bytes(b)
        assert inventory(root)['Contents/PlugIns/helper'][0]['assessment']=='no_x86_64'
    print('Thin, nested, legacy, universal, swapped, platform and 688 truncation checks passed')


if __name__=='__main__':
    main()
