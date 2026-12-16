"""Check the actual linked Darwin loader contract, including weak dispatch."""
import json,subprocess,struct,sys,re,collections
from pathlib import Path
from source import check,digest
EXPORTS=set('''
_x5_radv_contract_v1 _x5_radv_progress_v1 _x5_radv_binding_v1
_amdgpu_va_get_start_addr _amdgpu_va_manager_alloc _amdgpu_va_manager_deinit
_amdgpu_va_manager_init _amdgpu_va_manager_init2 _amdgpu_va_manager_query_sw_info
_amdgpu_va_range_alloc2 _amdgpu_va_range_free _radv_darwin_n48n_bo_handle
_radv_darwin_n48n_call _radv_darwin_scanout_acquire _radv_darwin_scanout_present
_radv_darwin_scanout_query _radv_darwin_scanout_register _radv_darwin_scanout_release
_radv_darwin_scanout_status _radv_darwin_set_service_class _vk_icdGetInstanceProcAddr
_vk_icdGetPhysicalDeviceProcAddr _vk_icdNegotiateLoaderICDInterfaceVersion'''.split())
LIBS={'@rpath/libvulkan_radeon.dylib','/System/Library/Frameworks/IOKit.framework/Versions/A/IOKit',
      '/usr/lib/libSystem.B.dylib','/usr/lib/libz.1.dylib','/usr/lib/libc++.1.dylib'}
def output(*argv):return subprocess.check_output(argv,text=True,encoding='utf8')
def imports(lines):
    groups=collections.Counter()
    for line in lines:
        if '(dynamically looked up)' in line:
            match=re.fullmatch(r'\s*\(undefined\) weak external _((?:annotate|ctx_roll|rmv|rra|sqtt|utrace|radv|vk_cmd_enqueue(?:_unless_primary)?|vk_common|wsi))_[A-Z]\w* \(dynamically looked up\)',line)
            check(match,'unexpected dynamic binding '+line)
            groups['weak_dispatch']+=1
        else:
            m=re.search(r'\(from (libSystem|IOKit|libc\+\+|libz)\)$',line)
            check(m is not None,'unrecognized provider '+line)
            groups[m[1]]+=1
    check(len(groups)==5,'missing provider')
    return dict(groups)
def audit(path):
    raw=path.read_bytes()
    magic,cpu,_,kind=struct.unpack_from('<4I',raw)
    check((magic,cpu,kind)==(0xfeedfacf,0x1000007,6),'expected x86_64 MH_DYLIB')
    exports=output('llvm-nm','-gjU',path).splitlines()
    check(set(exports)==EXPORTS and len(exports)==len(EXPORTS),'public ABI changed')
    libs={s.strip().split(' (compatibility')[0] for s in output('llvm-objdump','--macho','--dylibs-used',path).splitlines()[1:]}
    check(libs==LIBS,'library provider drift')
    providers=imports(output('llvm-nm','-mu',path).splitlines())
    for marker in (b'PhxBringup',b'NMXAccel',b'VK_AMD_shader_core_properties2',b'phoenix',b'hw.optional.avx2_0'):
        check(marker in raw,'missing '+marker.decode())
    return dict(sha256=digest(path),bytes=len(raw),exports=len(exports),imports=providers,
        libraries=sorted(libs),strong_dynamic=0)
if __name__=='__main__':print(json.dumps(audit(Path(sys.argv[1])),indent=2))
