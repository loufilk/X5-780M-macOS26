"""Compile the Metal edge probe and check the reviewed SPIR-V, without dispatch."""
from pathlib import Path
import ast,json,os,re,shutil,subprocess,tempfile
from source import check,digest
from translate import translate,layout,logical
ROOT=Path(__file__).resolve().parents[1]
SOURCE="931d6d5b46787fac704747b4b6ca6eda07cd55a24a4473788f60b32a2e27dd2a"
MODULE="2f31a05f76172869ba85fd1a7a6472a274e449fa53a2ce5ba7131d5a28d81f38"

def compile_edge(work,proof=None):
    if proof is None:proof=translate(ROOT/'X5Devices.m',work)
    header=(ROOT/'native/X5Edge.h').read_text(encoding='utf8')
    text=ast.literal_eval('('+header.split('static const char x5_edge_source[]=',1)[1].split(';\nenum {',1)[0]+')')
    src=work/'edge.metal'
    src.write_text(text,encoding='utf8',newline='\n')
    check(digest(src)==SOURCE,'unreviewed edge kernel')
    env=dict(os.environ,TMPDIR=str(work),TEMP=str(work),TMP=str(work),CLANG_MODULE_CACHE_PATH=str(work/'modules'))
    def run(*args):
        return subprocess.run([shutil.which(args[0]),*args[1:]],check=True,cwd=work,env=env,
                              text=True,stdout=subprocess.PIPE,timeout=90).stdout
    run('metal','-std=macos-metal2.4','-Werror','-c','edge.metal','-o','edge.air')
    run('metallib','edge.air','-o','edge.metallib')
    run('metal2vulkan','edge.metallib','edge.spv','--profile','gpu.json','--function','x5edge','--emit-meta','edge.json')
    layout(*(json.loads((work/name).read_bytes()) for name in ('render.json','edge.json')))
    run('spirv-val','--target-env','vulkan1.3','edge.spv')
    assembly=run('spirv-dis','edge.spv')
    logical(assembly,'GLCompute')
    check(sorted(map(int,re.findall(r'SpecId (\d+)',assembly)))==list(range(8)) and
          assembly.count('OpStore ')==1 and digest(work/'edge.spv')==MODULE,'unreviewed edge binary')
    return dict(source=SOURCE,spv=MODULE,compiler=proof['compiler'],dispatched=False)

if __name__=='__main__':
    work=ROOT/'build';work.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=work) as tmp:print(json.dumps(compile_edge(Path(tmp))))
