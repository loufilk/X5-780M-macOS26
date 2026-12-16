"""Run the actual Mesa transport source with synthetic kernel responses."""
from pathlib import Path
import os,subprocess,tempfile,sys
from source import check
HERE=Path(__file__).resolve().parent
def run(tree,nullarc):
    d=tree/'src/amd/common/darwin'
    with tempfile.TemporaryDirectory(dir=tree.parent) as name:
        tmp=Path(name)
        if os.name=='nt':
            (tmp/'sys').mkdir()
            (tmp/'sys/ioccom.h').write_text('/* No ioctl macros are expanded in these tests. */\n')
        flags=['-std=gnu11','-O1','-g','-fsanitize=address,undefined','-fno-sanitize-recover=all',
               '-I'+str(tmp),'-I'+str(tree/'src'),'-I'+str(tree/'include'),'-I'+str(tree/'include/darwin'),'-I'+str(d)]
        if os.name=='nt':flags.append('-Wl,--stack,33554432')
        env=dict(os.environ,ASAN_OPTIONS='detect_leaks=0',TEMP=name,TMP=name,TMPDIR=name)
        def test(src,*units):
            exe=tmp/(src.stem+('.exe' if os.name=='nt' else ''))
            subprocess.run([env.get('CC','clang'),*flags,src,*units,'-lpthread','-o',exe],
                           cwd=tmp,env=env,check=True,timeout=90)
            subprocess.run([exe],cwd=tmp,env=env,check=True,timeout=60)
        core=d/'ac_darwin_kext.c'
        test(HERE/'engines.c',d/'ac_darwin_sync.c')
        test(HERE/'payloads.c',d/'ac_darwin_sync.c')
        test(HERE/'thread_sync.c',d/'ac_darwin_sync.c')
        test(d/'test/acd_budget_test.c')
        test(d/'test/acd_kext_test.c',core)
        test(nullarc/'tests/test_mesa_phx_topology.c',core)
        text=(d/'ac_darwin_drm.c').read_text()
        start=text.index('static int\nacd_cmd_cs(')
        end=text.index('static int\nacd_cmd_ctx(',start)
        (tmp/'transaction.inc').write_text(text[start:end])
        test(HERE/'transaction.c',core,d/'ac_darwin_sync.c')
        lookup=text[text.index('static struct amdgpu_bo *\nbo_lookup_locked('):text.index('/* ---- DRM_AMDGPU_')]
        start=text.index('int\nacd_bo_free(')
        end=text.index('/* has_userptr',start)
        sweep=text[text.index('static void\nx5_drop_mappings('):text.index('static void\nacd_core_destroy(')]
        (tmp/'cpumap.inc').write_text(lookup+sweep+text[start:end])
        test(HERE/'cpumap.c')
        text=(d/'ac_darwin_iokit.c').read_text()
        start=text.index('static int\nx5_unique_service(')
        end=text.index('int\nacd_kext_open_iokit(',start)
        (tmp/'services.inc').write_text(text[start:end])
        test(HERE/'services.c')
        for fixture in ('session','waits','split','allocation','binding'):
            src=HERE/(fixture+'.c')
            if fixture=='session':
                text=(d/'ac_darwin_drm.c').read_text()
                start=text.index('static bool\nx5_phoenix_ready')
                end=text.index('/* Hello, live checks',start)
                (tmp/'session.inc').write_text(text[start:end])
                test(src)
            else:test(src,core)
if __name__=='__main__':run(*(Path(p).resolve() for p in sys.argv[1:]))
