"""Compile the same embedded Metal source used by X5Devices with Apple's Metal tools."""
import shutil,re,sys,ast,subprocess,os,hashlib,json
from pathlib import Path
from source import check,digest
# The Windows compiler records the absolute input filename in AIR even
# without debug information. Feed the reviewed bytes on stdin so moving
# a build cannot change the proof or leak the build path.
AIR = {
    "probe": "269c685ee2e56e59c55191d71c121748029f17b89ac083a676277cab278586ad",
    "edge": "b4bd499bbeb39b4599263af1608ab8916d1b8ef1cf8038cb8b6e197a86d6949a",
    "relay": "abb3a84af598623181c9b0b3b448ec6de8387c583f9ea81dc835ed497b38616d"
}

def compile_air(work,stem,env):
    check(stem in AIR,'unexpected AIR input')
    src=work/(stem+'.metal')
    output=work/(stem+'.air')
    tool=shutil.which('metal')
    check(tool and src.is_file() and not src.is_symlink(),'missing Metal compiler or source')
    data=src.read_bytes()
    subprocess.run([tool,'-std=macos-metal2.4','-Werror','-x','metal','-c','-','-o',output.name],
                   input=data,cwd=work,env=env,check=True,timeout=90,stdout=subprocess.PIPE)
    actual=digest(output)
    check(actual==AIR[stem] and src.read_bytes()==data,'unexpected AIR or changed input '+stem)
    return actual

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
    compile_air(work,'probe',env)
    run('metallib','probe.air','-o','probe.metallib')
    lib=(work/'probe.metallib').read_bytes()
    check(lib[:4]==b'MTLB' and all(s in lib for s in (b'x5v\0',b'x5f\0',b'x5c\0')),'invalid Metal library')
    return dict(compiler=version,source=digest(work/'probe.metal'),air=digest(work/'probe.air'),library=digest(work/'probe.metallib'))
if __name__=='__main__':
    print(json.dumps(compile_msl(Path(sys.argv[1]),Path(sys.argv[2]).resolve())))
