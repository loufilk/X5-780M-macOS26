"""Compile the real Metal and accelerator surface paths with in-process stand-ins."""
from pathlib import Path
import json,os,subprocess,sys,tempfile
from replay import HERE,ROOT,patch_data,check,digest

def exercise(base):
    def patched(tag,path):
        p=base/'src'/path
        return patch_data(tag,p.name,p.read_bytes()).decode()
    build=ROOT/'build';build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build) as folder:
        tmp=Path(folder)
        env=dict(os.environ,TEMP=folder,TMP=folder,TMPDIR=folder,
                 ASAN_OPTIONS='detect_leaks=0:halt_on_error=1',UBSAN_OPTIONS='halt_on_error=1')
        def section(code,name,first,last):
            check(code.count(first)==1 and code.count(last)==1,('section',name))
            data=code[code.index(first):code.index(last,code.index(first))]
            (tmp/name).write_text(data,encoding='utf8',newline='\n')
        def run(source):
            cpp=source.endswith('.cpp')
            cc=env.get('CXX','clang++') if cpp else env.get('CC','clang')
            flags=['-std=c++17' if cpp else '-std=gnu11','-Wall','-Wextra','-Werror','-O1',
                   '-pthread','-I'+str(ROOT),'-I'+folder]
            if env.get('X5_SANITIZE')=='1':flags+=['-fsanitize=address,undefined','-fno-sanitize-recover=all']
            exe=tmp/(Path(source).stem+('.exe' if os.name=='nt' else ''))
            extra=[]
            if source=='surface_chain.cpp':
                obj=tmp/'link.o'
                subprocess.run([env.get('CC','clang'),'-std=gnu11',*flags[1:],'-DX5_MARK_CHAIN',
                                '-Dmain=x5_standalone_link','-c',HERE/'surface_link.c','-o',obj],
                                cwd=tmp,env=env,timeout=60,check=True)
                extra=[obj]
            subprocess.run([cc,*flags,HERE/source,*extra,'-o',exe],cwd=tmp,env=env,timeout=60,check=True)
            subprocess.run([exe],cwd=tmp,env=env,timeout=60,check=True)
        metal=patched('metal','nmplugin/nvmtl_vk.c')
        section(metal,'MarkLink.inc','static io_connect_t g_phx_mark_conn;', '/* 1 when NVAccel publishes NVAccelSurfaceWait')
        run('surface_link.c')
        gpu=patched('gpu','phxbringup/PhxBringup.cpp')
        section(gpu,'MarkRoute.inc','struct PhxSurfShareEsc {','IOReturn IOAccelPhxNativeClient::doWaitSeq(')
        run('surface_route.cpp')
        accel=patched('present','phxaccel/accel/nvrm-accel.cpp')
        section(accel,'MarkTable.inc','struct NVSurfPending {','static bool nvSurfWaitReady(unsigned int id,const uint64_t *expected)\n{')
        section(accel,'MarkEscape.inc','static unsigned nvSurfGpuEscape(', 'static IOReturn nvAccelSurfVram(struct NVRMSurfShareEsc *p, task_t task, unsigned cmd)\n{')
        section(accel,'MarkWait.inc','static bool nvSurfWaitReady(unsigned int id,const uint64_t *expected)\n{','SYSCTL_INT(_debug, OID_AUTO, nvaccel_surface_gpu,')
        section(accel,'MarkFlip.inc','static IOReturn nvAccelSubmitReady(', 'static bool nvAccelIopAsyncBusy(const void *pipe)\n{')
        check(accel.count('nvAccelSubmitReady(')==3 and 'if (!nvSurfWaitReady(_ZN' in accel and
              'if (!nvSurfWaitReady(s->getSurfaceID())) return kIOReturnSuccess;' in accel,'unchecked wait')
        section(accel,'AsyncData.inc','struct NVIopAsync {','static uint64_t nvAccelFlipWaitUs(IOService *fb)\n{')
        section(accel,'AsyncWork.inc','static bool nvAccelIopAsyncBusy(const void *pipe)\n{','static bool nvAccelIopFlip(IOService *fb, unsigned head, IOSurface *s, void *pipe)\n{')
        abi='src/phxaccel/nvrm_surfshare_abi.h'
        manifest=json.loads((HERE/'kernel.json').read_bytes())
        data=(base/abi).read_bytes().replace(b'\r\n',b'\n')
        check(digest(data)==manifest['source'][abi],'wrong surface ABI')
        (tmp/'nvrm_surfshare_abi.h').write_bytes(data)
        run('surface_table.cpp')
        run('surface_chain.cpp')
if __name__=='__main__':exercise(Path(sys.argv[1]).resolve())
