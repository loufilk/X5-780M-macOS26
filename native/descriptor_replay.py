"""Exercise the pinned plugin's descriptor routines with local Vulkan fixtures."""
from pathlib import Path
import json,os,re,subprocess,sys,tempfile
ROOT=Path(__file__).resolve().parents[1]
sys.path.insert(0,str(ROOT))
from apply26 import check,patch_data,digest

def prepare(base,tmp):
    manifest=json.loads((ROOT/'metal_sources.json').read_text())
    def load(file,tag=None):
        rel='src/nmplugin/'+file
        data=(base/rel).read_bytes().replace(b'\r\n',b'\n')
        if tag:data=patch_data(tag,file,data)
        check(digest(data)==manifest[rel],'descriptor pin '+file)
        return data
    for file in ['nvmtl_vk.h','nvmtl_cmd_refusal.h','nvmtl_sample_positions.h','nvmtl_sampler_desc.h']:
        (tmp/file).write_bytes(load(file,'sampler' if file=='nvmtl_vk.h' else None))
    src=load('nvmtl_vk.c','metal').decode()
    def one(pattern):
        matches=re.findall(pattern,src,re.S|re.M)
        check(len(matches)==1,'descriptor source drift '+pattern)
        return matches[0]
    def method(key):
        return one(r'^(?:static )?\w+ '+key+r'\([^;{]+?\)\s*\{.*?^\}')
    fields=[one(r'^#define NVMTL_NBUF .*?^#define NVMTL_DISPATCH_PC_BYTES [0-9]+'),
            one(r'^enum \{ NVMTL_SLOT_NONE .*?^#define NVMTL_EMB_KEYMAX [0-9]+'),
            one(r'^typedef struct \{ nvmtl_slot s\[2\].*?\} nvmtl_bindtable;'),
            method('nvmtl_bind_slot'),method('nvmtl_vk_bind_buffer_offset')]
    stages=[method('nvmtl_desc_pool_open'),method('binding_type'),method('nvmtl_vk_bind_storage_view'),method('nvmtl_vk_bind_texel_view'),
            one(r'^static VkDescriptorSet nvmtl_snapshot_set_m\([^;{]+?\);'),
            method('nvmtl_snapshot_set_t'),
            one(r'^typedef struct \{\n    VkWriteDescriptorSet w\[NVMTL_NBIND\];.*?\} X5DescriptorBatch;'),
            one(r'^#define NVMTL_E78_HAS.*?^#define NVMTL_COPY_HAS[^\n]+'),
            method('nvmtl_snapshot_set_md'),method('nvmtl_snapshot_set_c')]
    (tmp/'Stages.inc').write_text('\n'.join(stages)+'\n',encoding='utf8')
    (tmp/'Slots.inc').write_text('\n'.join(fields)+'\n',encoding='utf8')

def test(base,include):
    (ROOT/'build').mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=ROOT/'build') as name:
        tmp=Path(name)
        prepare(base,tmp)
        out=tmp/('slots.exe' if os.name=='nt' else 'slots')
        flags=['-fsanitize=address,undefined','-fno-sanitize-recover=all'] if os.getenv('X5_SANITIZE')=='1' else []
        args=[os.getenv('CC','clang'),'-std=gnu11','-O1','-Wall','-Wextra','-Werror','-pthread',
              '-I'+str(tmp),'-I'+str(ROOT),'-I'+str(include),*flags,ROOT/'native/descriptor_replay.c','-o',out]
        env=dict(os.environ,TMP=name,TEMP=name,TMPDIR=name)
        subprocess.run(args,cwd=tmp,env=env,check=True,timeout=90)
        subprocess.run([out],cwd=tmp,env=env,check=True,timeout=45)
if __name__=='__main__':test(*(Path(p).resolve() for p in sys.argv[1:]))
