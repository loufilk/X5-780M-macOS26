"""Run the bounded fixed-IB test on a host CPU with synthetic hardware completion."""
import os
import sys
import subprocess
import tempfile
from pathlib import Path
from pins import HERE, ROOT, images
from replay import prepare
from mes_replay import compile_mes

def run(base, archive):
    build = ROOT/"build"
    build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build) as d:
        tmp = Path(d)
        prepare(base, tmp)
        env = dict(os.environ, TMPDIR=d, TMP=d, TEMP=d, ASAN_OPTIONS="detect_leaks=0")
        flags = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"] if env.get("X5_SANITIZE")=="1" else []
        obj = compile_mes(base,tmp,env,flags)
        exe = tmp/("ring.exe" if os.name=="nt" else "ring")
        subprocess.run([env.get("CXX","clang++"), "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror",
                        "-I"+d, "-I"+str(ROOT), "-I"+str(tmp/"src"), "-I"+str(tmp/"src/phxbringup"),
                        *flags, HERE/"ring_replay.cpp", obj, "-o", exe], env=env,cwd=d,check=True,timeout=100)
        payload = b"".join(data for _,_,data in images(archive))
        subprocess.run([exe], input=payload, env=env,cwd=d,check=True,timeout=60)

if __name__=="__main__":
    run(*(Path(p).resolve() for p in sys.argv[1:]))
