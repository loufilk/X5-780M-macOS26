"""Compile the Metal indirect-argument producer and check the reviewed SPIR-V, without dispatch."""
from pathlib import Path
import ast,json,os,re,shutil,subprocess,tempfile
from source import check,digest
from translate import translate,layout,logical
ROOT=Path(__file__).resolve().parents[1]
SOURCE="e44b23f18b6b39a618a74fefa3a5140a056fd04e6d4ce6695ae8ac28d2ed16c9"
MODULE="d5d585f4a21604cfa3b8c95e296e4cb0434c636b1e71096188f843163afc81c4"

def compile_relay(work,proof=None):
    if proof is None:proof=translate(ROOT/'X5Devices.m',work)
    header=(ROOT/'native/X5Relay.h').read_text(encoding='utf8')
    text=ast.literal_eval('('+header.split('static const char x5_relay_source[]=',1)[1].split(';\nenum {',1)[0]+')')
    src=work/'relay.metal'
    src.write_text(text,encoding='utf8',newline='\n')
    check(digest(src)==SOURCE,'unreviewed relay kernel')
    env=dict(os.environ,TMPDIR=str(work),TEMP=str(work),TMP=str(work),CLANG_MODULE_CACHE_PATH=str(work/'modules'))
    def run(*args):
        return subprocess.run([shutil.which(args[0]),*args[1:]],check=True,cwd=work,env=env,
                              text=True,stdout=subprocess.PIPE,timeout=90).stdout
    run('metal','-std=macos-metal2.4','-Werror','-c','relay.metal','-o','relay.air')
    run('metallib','relay.air','-o','relay.metallib')
    run('metal2vulkan','relay.metallib','relay.spv','--profile','gpu.json','--function','x5relay','--emit-meta','relay.json')
    layout(*(json.loads((work/name).read_bytes()) for name in ('render.json','relay.json')))
    run('spirv-val','--target-env','vulkan1.3','relay.spv')
    assembly=run('spirv-dis','relay.spv')
    logical(assembly,'GLCompute')
    check(sorted(map(int,re.findall(r'SpecId (\d+)',assembly)))==list(range(8)) and
          assembly.count('OpAccessChain %_ptr_StorageBuffer_v4uint')==3 and
          assembly.count(' UMax ')==2 and assembly.count(' UMin ')==2 and
          assembly.count('OpUDiv %v3uint')==1 and assembly.count('OpUMod %v3uint')==1 and
          assembly.count('OpStore ')==1 and digest(work/'relay.spv')==MODULE,'unreviewed relay binary')
    return dict(source=SOURCE,spv=MODULE,compiler=proof['compiler'],dispatched=False)

if __name__=='__main__':
    work=ROOT/'build';work.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=work) as tmp:print(json.dumps(compile_relay(Path(tmp))))
