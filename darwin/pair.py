"""Inspect a staged Darwin Metal and RADV pair offline. No dynamic loading."""
from pathlib import Path
from stage import inspect
from pages import verify
from source import check,digest
from icd import output
import json,sys,re
MAC='NVMTLDriver.bundle/Contents/MacOS/'
PLUGIN=MAC+'NVMTLDriver'
PROBE='X5Devices'
XLATE=MAC+'libnvmtl_translate.dylib'
LIBRARY='ae0fa012a5b0917ebcfee17a5c5d467e94c8f0dea7c62d45c58e033abc6eab58'
def local(root,rel):
    path=root/rel
    check(path.is_file() and path.resolve()==path,'missing or redirected '+rel)
    return path
def probe_flags(rt):
    return ['-D'+key+'="'+digest(local(rt.resolve(),file))+'"' for key,file in
            [('X5_PLUGIN_SHA',PLUGIN),('X5_RADV_SHA','nvmtl/libvulkan_radeon.dylib')]]

def pair(runtime,work):
    result=inspect_runtime(runtime)
    driver=result['driver']
    src=work/'b/src/amd/vulkan/libvulkan_radeon.dylib'
    recorded=json.loads((work/'icd.json').read_text())
    check(driver['sha256']==digest(src)==recorded['sha256'],'different RADV build')
    check(all(driver[k]==v for k,v in recorded.items()),'ICD audit changed')
    return result

def inspect_runtime(runtime):
    """Verify the staged files without relying on the original build directory."""
    root=runtime.resolve(strict=True)
    local(root,'nvmtl/radeon_icd.json')
    src=local(root,'nvmtl/libvulkan_radeon.dylib')
    driver=inspect(root/'nvmtl')
    from queue_probe import inspect as queue_info
    result={'driver':driver,'queue':queue_info(local(root,'X5Queue'),src)}
    if (root/'X5Render').exists():
        from render_probe import inspect as render_info
        result['render']=render_info(local(root,'X5Render'),src)
    for role,name,kind in [('plugin',PLUGIN,8),('probe',PROBE,2)]:
        file=local(root,name)
        raw=file.read_bytes()
        pages=verify(raw,kind)
        imports=set(output('llvm-nm','-ju',file).splitlines())
        check({'_dlopen','_dlsym','_dladdr','_realpath$DARWIN_EXTSN'}<=imports,'image identity imports')
        for marker in (b'x5_radv_contract_v1',b'/nvmtl/libvulkan_radeon.dylib',b'/'+PLUGIN.encode()):
            check(marker in raw,'missing sibling binding')
        if kind==8:
            check(b'vk_icdGetInstanceProcAddr' in raw and b'X5: incompatible RADV' in raw,'plugin gate')
            exports=set(output('llvm-nm','-gjU',file).splitlines())
            check({'_OBJC_CLASS_$_NVMTLDevice','_x5_metal_progress_v1','_x5_metal_binding_v1','_x5_metal_refusals_v1','_nvmtl_vk_cmd_counts'}<=exports and
                  b'x5_radv_binding_v1' in raw and b'x5_radv_progress_v1' in raw,'Metal progress export')
        else:
            check(all(digest(local(root,f)).encode() in raw for f in (PLUGIN,'nvmtl/libvulkan_radeon.dylib')),
                  'Metal image pairing')
            check(b'x5_metal_progress_v1' in raw and b'verified_buffers' in raw and
                  b'x5_metal_binding_v1' in raw and b'nvmtl_vk_cmd_counts' in raw and b'plugin_submissions' in raw and
                  b'x5_metal_refusals_v1' in raw and b'refusals' in raw and b'setScissorRect:' in raw and
                  b'copyFromBuffer:sourceOffset:sourceBytesPerRow:' in raw and b'roundtrip_pixels' in raw and
                  b'--metal-relay' in raw and b'metal_indirect' in raw and b'x5relay' in raw and
                  b'dispatchThreadgroupsWithIndirectBuffer:indirectBufferOffset:threadsPerThreadgroup:' in raw and
                  b'--metal-edges' in raw and b'grid_sha256' in raw and b'metal_3d_grids' in raw and b'x5edge' in raw and
                  b'dispatchThreads:threadsPerThreadgroup:' in raw,'Metal progress consumer')
            check({'_MTLCopyAllDevices','_class_getImageName','_CC_SHA256'}<=imports,'probe identity')
            # clang can emit the two vector comparison constants in reverse order.
            pin=bytes.fromhex(LIBRARY)
            check(pin[:16] in raw and pin[16:] in raw and b'--precompiled' in raw,'library pin')
        result[role]=dict(pages=pages,sha256=digest(file))
    if (root/'Startup').exists():
        startup={}
        for name,key in (('X5Preflight',b'--registry'),('X5Boot',b'--initialize-x5'),
                         ('X5Mes',b'x5-start'),('X5Ring',b'--repeat-x5')):
            file=local(root,'Startup/'+name)
            raw=file.read_bytes()
            pages=verify(raw,2)
            symbols=set(output('llvm-nm','-ju',file).splitlines())
            check(key in raw and '_IORegistryEntryGetParentEntry' in symbols and
                  '_IORegistryEntryGetRegistryEntryID' in symbols,'startup identity '+name)
            if name=='X5Boot':check(b'--idle-check' in raw,'missing CP sampler')
            writable=any(s.startswith(('_IOConnect','_IOServiceOpen','_IORegistryEntrySet')) for s in symbols)
            check(writable==(name!='X5Preflight'),'startup access '+name)
            startup[name]=dict(sha256=digest(file),pages=pages)
        check(len({entry['sha256'] for entry in startup.values()})==4,'duplicate startup program')
        result['startup']=startup
    return result
if __name__=='__main__':print(json.dumps(pair(*(Path(x) for x in sys.argv[1:])),indent=2))
