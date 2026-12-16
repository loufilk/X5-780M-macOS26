"""Compile the plugin queue functions unedited against the pinned Metal backend structs."""
from pathlib import Path
import json,os,re,subprocess,sys,tempfile
HERE=Path(__file__).resolve().parent
ROOT=HERE.parent
sys.path.insert(0,str(ROOT))
from apply26 import patch_data,check,digest

def prepare_queue(base,tmp):
    pins=json.loads((ROOT/'metal_sources.json').read_text())
    def load(name,key=None):
        relative='src/nmplugin/'+name
        data=(base/relative).read_bytes().replace(b'\r\n',b'\n')
        if key:data=patch_data(key,name,data)
        check(digest(data)==pins[relative],'unexpected Metal input '+name)
        return data
    for name in ['nvmtl_vk.h','nvmtl_cmd_refusal.h','nvmtl_sample_positions.h','nvmtl_sampler_desc.h']:
        (tmp/name).write_bytes(load(name,'sampler' if name=='nvmtl_vk.h' else None))
    src=load('nvmtl_vk.c','metal').decode()
    def one(pattern):
        hits=re.findall(pattern,src,re.M|re.S)
        check(len(hits)==1,'missing or duplicate '+pattern)
        return hits[0]
    fields=[one(r'^typedef struct \{ nvk_cmdbuf cb; [^\n]*\} nvmtl_prologue;'),
            one(r'^struct nvmtl_inflight \{ nvk_cmdbuf [^\n]*\};')]
    methods=[one(r'^(?:static )?(?:int|void|long|VkResult) '+key+r'\([^;{]*\)\s*\{.*?^\}')
             for key in ['x5_queue_issue','nvmtl_gpu_wait_budget_ms','nvmtl_pre_drop','nvmtl_vk_submit_begin_at','nvmtl_vk_submit_finish']]
    record=one(r'^static _Atomic uint64_t x5Refused\[4\];.*?^int x5_metal_refusals_v1\([^;]+?\n\{.*?^\}')
    setup=[record]+[one(r'^(?:static )?(?:int|void|VkResult|VkCommandPool) '+key+r'\([^;{]*\)\s*\{.*?^\}')
           for key in ['nvmtl_opaque_AllocateCommandBuffers','nvmtl_keep_pool_pop','nvmtl_keep_pool_push',
                       'nvmtl_cmd_refused','nvmtl_vk_cmd_counts','nvmtl_vk_cmd_begin','x5_command_release']]
    def method(key):
        return one(r'^(?:static )?(?:inline )?\w+\s+'+key+r'\([^;{]*?\)\s*\{[^;]*?;.*?^\}')
    meter=[method(key) for key in ('x5_metal_binding_v1','x5_metal_progress_v1')]
    (tmp/'Meter.inc').write_text('\n'.join(meter)+'\n',encoding='utf8')
    compute=[one(r'^#define NVMTL_DISPATCH_PC_BYTES [0-9]+'),method('nvmtl_vk_tg_reject'),method('nvmtl_vk_cmd_dispatch_threads'),
             method('nvmtl_vk_cmd_dispatch_indirect_tg'),method('nvmtl_vk_cmd_dispatch_indirect')]
    (tmp/'Compute.inc').write_text('\n'.join(compute)+'\n',encoding='utf8')
    (tmp/'Variant.inc').write_text(method('nvmtl_compute_variant')+'\n',encoding='utf8')
    graphics=[method(key) for key in ('nvmtl_vk_cmd_set_viewport','nvmtl_vk_cmd_bind_pipeline','nvmtl_vk_cmd_set_scissor')]
    graphics.extend([one(r'^#define NVMTL_STENCIL_EMU_OFFSET[^\n]+'),
                     one(r'^#define NVMTL_SEMU_DRAW\(c, DRAW\).*?^\} while \(0\)')])
    graphics.extend(method(key) for key in ('nvmtl_fetch_barrier','nvmtl_fetch_split','nvmtl_vk_cmd_draw'))
    transfers=[one(r'^static __thread uint32_t g_copy_aspect_override, g_copy_bpp_override;')]
    transfers.extend(method(key) for key in ('nvmtl_copy_aspect','nvmtl_barrier_aspect','x5_nv_option','x5_nv_swap','x5_nv_plan','nvmtl_sample_info',
        'img_to','nvmtl_vk_cmd_barrier','nvmtl_vk_cmd_copy_buffer_to_image_level_layer',
        'nvmtl_vk_cmd_copy_image_to_buffer_level_layer'))
    (tmp/'Transfers.inc').write_text('\n'.join(transfers)+'\n',encoding='utf8')
    (tmp/'Graphics.inc').write_text('\n'.join(graphics)+'\n',encoding='utf8')
    (tmp/'CommandPool.inc').write_text('\n'.join(setup)+'\n',encoding='utf8')
    extra=[one(r'^static int '+name+r'\([^;{]*\)\s*\{.*?^\}')
           for name in ['nvmtl_vk_zero_dummies','nvmtl_vk_sparse_bind']]
    (tmp/'ExtraSubmits.inc').write_text('\n'.join(extra)+'\n',encoding='utf8')
    async_type=one(r'^typedef struct \{ nvmtl_inflight infl; [^\n]*\} nvmtl_asyncup;')
    finish=one(r'^static void nvmtl_asyncup_finish\([^;{]*\)\s*\{.*?^\}')
    (tmp/'AsyncFinish.inc').write_text(async_type+'\n'+finish+'\n',encoding='utf8')
    (tmp/'MetalTypes.inc').write_text('\n'.join(fields)+'\n')
    (tmp/'MetalSubmit.inc').write_text('\n'.join(methods)+'\n',encoding='utf8',newline='\n')

def compile_queue(base,include,tmp,env,flags,standalone=False):
    prepare_queue(base,tmp)
    out=tmp/('metal-test.exe' if os.name=='nt' else 'metal-test') if standalone else tmp/'metal_queue.o'
    cmd=[env.get('CC','clang'),'-std=gnu11','-O1','-Wall','-Wextra','-Werror','-Wno-missing-field-initializers',
         '-I'+str(tmp),'-I'+str(ROOT),'-I'+str(include),'-pthread',*flags,
         '-DX5_UNIT' if standalone else '-c',HERE/'metal_queue.c','-o',out]
    subprocess.run(cmd,cwd=tmp,env=env,timeout=90,check=True)
    return out

def check_queue(base,include):
    build=ROOT/'build';build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build) as name:
        tmp=Path(name)
        env=dict(os.environ,TMP=name,TEMP=name,TMPDIR=name,ASAN_OPTIONS='detect_leaks=0',UBSAN_OPTIONS='halt_on_error=1')
        env.pop('NVRM_FLUSH_TIMEOUT_MS',None)
        flags=['-fsanitize=address,undefined','-fno-sanitize-recover=all'] if os.getenv('X5_SANITIZE')=='1' else []
        exe=compile_queue(base,include,tmp,env,flags,True)
        subprocess.run([exe],cwd=tmp,env=env,check=True,timeout=35)
if __name__=='__main__':check_queue(*(Path(p).resolve() for p in sys.argv[1:]))
