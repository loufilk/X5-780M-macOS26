"""Run the bounded fixed-IB test on a host CPU with synthetic hardware completion."""
import os
import sys
import subprocess
import tempfile
from pathlib import Path
from pins import HERE, ROOT, images
from replay import prepare
from mes_replay import compile_mes

def run(base, archive, mesa=None):
    build = ROOT/"build"
    build.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=build) as d:
        tmp = Path(d)
        prepare(base, tmp)
        env = dict(os.environ, TMPDIR=d, TMP=d, TEMP=d, ASAN_OPTIONS="detect_leaks=0")
        flags = ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"] if env.get("X5_SANITIZE")=="1" else []
        obj = compile_mes(base,tmp,env,flags)
        units=[HERE/'ring_replay.cpp',obj]
        if mesa is not None:
            env.pop("RADV_DARWIN_MOCK",None)
            if os.name=="nt":
                (tmp/"sys").mkdir()
                (tmp/"sys/ioccom.h").write_text("/* no ioctl expansion */\n")
            src=mesa/"src/amd/common/darwin"
            includes=["-isystem"+str(p) for p in (mesa/"src",mesa/"include",mesa/"include/darwin",src)]
            subprocess.run([env.get("CC","clang"),"-std=gnu11","-O1",*flags,"-I"+d,*includes,
                            "-c",src/"ac_darwin_kext.c","-o",tmp/"kext.o"],env=env,cwd=d,check=True,timeout=90)
            units=[*includes,HERE/"wire.cpp",obj,tmp/"kext.o","-lpthread"]
        exe = tmp/("ring.exe" if os.name=="nt" else "ring")
        subprocess.run([env.get("CXX","clang++"), "-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror",
                        "-I"+d, "-I"+str(ROOT), "-I"+str(tmp/"src"), "-I"+str(tmp/"src/phxbringup"),
                        *flags, *units, "-o", exe], env=env,cwd=d,check=True,timeout=100)
        payload = b"".join(data for _,_,data in images(archive))
        subprocess.run([exe], input=payload, env=env,cwd=d,check=True,timeout=60)

if __name__=="__main__":
    run(*(Path(p).resolve() for p in sys.argv[1:]))
