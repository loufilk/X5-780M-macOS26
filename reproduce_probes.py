"""Cross-compile X5Devices, check its Mach-O header and imports. Never launch it."""
from pathlib import Path
import argparse, os, struct, subprocess, tempfile
ROOT=Path(__file__).resolve().parent
def main():
    ap=argparse.ArgumentParser(description=__doc__)
    ap.add_argument('sdk',type=Path)
    args=ap.parse_args()
    sdk=args.sdk.resolve(strict=True)
    base=ROOT/'build'
    base.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=base) as tmp:
        env=dict(os.environ,TMP=tmp,TEMP=tmp,TMPDIR=tmp)
        def run(*args):
            return subprocess.run(args,check=True,cwd=tmp,env=env,stdout=subprocess.PIPE,
                                  text=True,timeout=90).stdout
        target=['-target','x86_64-apple-macos26.0','-isysroot',sdk,'-fblocks',
                '-fobjc-arc','-Wall','-Werror','-O2']
        cc=env.get('CC','clang')
        run(cc,*target,'-fsyntax-only',ROOT/'X5Movie.m',ROOT/'X5Power.m')
        run(cc,*target,'-c',ROOT/'X5Devices.m','-o','devices.o')
        frameworks=['CoreFoundation','IOKit','Foundation','CoreAudio','AVFoundation','CoreMedia','Metal']
        run(env.get('LD64','ld64.lld.exe' if os.name=='nt' else 'ld64.lld'),'-arch','x86_64','-platform_version','macos','26.0','26.1',
            '-syslibroot',sdk,'-L'+str(sdk/'usr/lib'),'-F'+str(sdk/'System/Library/Frameworks'),
            '-lSystem','-lobjc',*[a for fw in frameworks for a in ('-framework',fw)],
            'devices.o','-o','X5Devices')
        image=(Path(tmp)/'X5Devices').read_bytes()
        magic,cpu,_,kind=struct.unpack_from('<4I',image)
        for token in (b'--links',b'--panel-clock',b'AirportMtkBtFw',b'SimpleMtkBtFw',b'FirmwareLoaded',
                      b'io.miniyv.yt6801ethernet',b'debug.phxfb_refresh_mhz'):
            if token+b'\0' not in image:raise ValueError('missing probe marker '+token.decode())
        if (magic,cpu,kind)!=(0xfeedfacf,0x1000007,2):raise ValueError('Mach-O architecture or type')
        imports=set(run(env.get('LLVM_NM','llvm-nm'),'-ju','X5Devices').splitlines())
        required={'_MTLCopyAllDevices','_IORegistryEntryIDMatching','_AudioObjectGetPropertyData',
                  '_CMVideoFormatDescriptionGetDimensions','_sysctlbyname','_getifaddrs','_dladdr','_dlopen','_dlsym','_class_getImageName','_CC_SHA256','_dispatch_data_create'}
        if required-imports:raise ValueError('missing imports '+repr(sorted(required-imports)))
        print('X5Devices x86_64 macOS 26 linked, twelve probe imports verified. No runtime or MSL compilation.')
if __name__=='__main__':main()
