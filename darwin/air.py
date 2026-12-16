"""Compile the same embedded Metal source used by X5Devices with Apple's Metal tools."""
import shutil,re,sys,ast,subprocess,os,hashlib,json
from pathlib import Path
from source import check,digest
def embedded(src):
    text=src.read_text(encoding='utf8')
    code=text.split('NSString *msl=@',1)[1].split(';\n    NSError *err=',1)[0]
    return ast.literal_eval('('+code+')')
def compile_msl(src,work):
    work.mkdir(parents=True,exist_ok=True)
    program=embedded(src)
    check('vertex X5Varying x5v' in program and 'fragment float4 x5f' in program,'missing stages')
    (work/'probe.metal').write_text(program,encoding='utf8',newline='\n')
    env=dict(os.environ,TMPDIR=str(work),TEMP=str(work),TMP=str(work),CLANG_MODULE_CACHE_PATH=str(work/'modules'))
    def run(*args):
        return subprocess.run([shutil.which(args[0]),*args[1:]],env=env,cwd=work,check=True,timeout=90,stdout=subprocess.PIPE,text=True).stdout
    version=run('metal','--version').splitlines()[0]
    run('metal','-std=macos-metal2.4','-Werror','-c','probe.metal','-o','probe.air')
    run('metallib','probe.air','-o','probe.metallib')
    lib=(work/'probe.metallib').read_bytes()
    check(lib[:4]==b'MTLB' and all(s in lib for s in (b'x5v\0',b'x5f\0',b'x5c\0')),'invalid Metal library')
    return dict(compiler=version,source=digest(work/'probe.metal'),air=digest(work/'probe.air'),library=digest(work/'probe.metallib'))
if __name__=='__main__':
    print(json.dumps(compile_msl(Path(sys.argv[1]),Path(sys.argv[2]).resolve())))
