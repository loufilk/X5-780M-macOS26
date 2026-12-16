"""Cross-link the translated compute and rendering probe with its sibling ICD digest. Never launches it."""
from pathlib import Path
import os,subprocess,tempfile,sys,json
from source import check,digest
from pages import verify
from shaderpack import pack
from icd import output,audit
ROOT=Path(__file__).resolve().parents[1]
def inspect(file,dylib):
    raw=file.read_bytes()
    pages=verify(raw,2)
    pin=digest(dylib)
    check(pin.encode() in raw,'probe ABI pin')
    for word in (b'x5_radv_contract_v1',b'x5_radv_progress_v1',b'x5_radv_binding_v1',b'vk_icdGetInstanceProcAddr',
                 b'vkCmdDispatch',b'vkCmdDraw',b'vkCmdSetScissor',b'raster_pixels',b'guard_bytes',b'roundtrip_pixels',b'vkQueueSubmit',b'vkCmdCopyImageToBuffer',b'vkCmdCopyBufferToImage',
                 b'vkCreateComputePipelines',b'vkCreateGraphicsPipelines',b'vkWaitForFences',b'--native-render',b'--native-compute',
                 b'--graphics-first',b'--compute-first',b'producer_records',b'vkCreateSemaphore',b'vkCmdDispatchIndirect',
                 b'--edges-graphics',b'--edges-compute',b'edge_grids',b'checked_bytes',b'grid_sha256'):
        check(word in raw,'missing queue entry '+word.decode())
    imports=set(output('llvm-nm','-ju',file).splitlines())
    check({'_dlopen','_dladdr','_dlsym','_CC_SHA256_Update','_CC_SHA256','__NSGetExecutablePath'}<=imports,'probe identity')
    check(not any(sym.startswith('_vk') for sym in imports),'Vulkan loader dependency')
    return dict(sha256=digest(file),icd=pin,pages=pages)
def build(rt,sdk,include):
    lib=rt/'nvmtl/libvulkan_radeon.dylib'
    pin=audit(lib)['sha256']
    dst=rt/'X5Render'
    check(not dst.exists(),'output already exists')
    with tempfile.TemporaryDirectory(dir=rt.parent) as tmp:
        proof=pack(Path(tmp),True)
        env=dict(os.environ,TEMP=tmp,TMP=tmp,TMPDIR=tmp)
        def run(*args):subprocess.run(args,cwd=tmp,env=env,check=True,timeout=90)
        run('clang++','-target','x86_64-apple-macos26.0','-isysroot',sdk,'-std=c++17','-DX5_DIRECT','-DX5_EDGES','-DX5_RELAY','-fno-rtti','-I'+str(tmp),
            '-O2','-Werror','-Wall','-Wextra','-Wno-missing-field-initializers','-I'+str(include),'-I'+str(ROOT),
            '-DX5_DYLIB_SHA="'+pin+'"','-c',ROOT/'gpu26.cpp','-o','render.o')
        run(env.get('LD64','ld64.lld.exe' if os.name=='nt' else 'ld64.lld'),'-arch','x86_64',
            '-platform_version','macos','26.0','26.1','-syslibroot',sdk,'-L'+str(sdk/'usr/lib'),
            '-adhoc_codesign','render.o','-lSystem','-lc++','-o','X5Render')
        result=inspect(Path(tmp)/'X5Render',lib)
        result['translation']=proof
        (Path(tmp)/'X5Render').rename(dst)
    return result
if __name__=='__main__':print(json.dumps(build(*(Path(a).resolve() for a in sys.argv[1:]))))
