"""Host-only connection between the startup client and patched kernel methods."""
from pathlib import Path
import os
import subprocess
import sys
import tempfile
from pins import ROOT, HERE, check, images
from replay import prepare

def run(base, archive):
    root = ROOT/"build"
    root.mkdir(exist_ok=True)
    check(archive)
    payload = b"".join(data for _, _, data in images(archive))
    with tempfile.TemporaryDirectory(dir=root) as d:
        tmp = Path(d)
        prepare(base, tmp)
        env = dict(os.environ, TMPDIR=d, TEMP=d, TMP=d, ASAN_OPTIONS="detect_leaks=0")
        flags = ["-std=c++17", "-O1", "-Wall", "-Wextra", "-Werror", "-pthread",
                 "-I"+d, "-I"+str(ROOT), "-I"+str(tmp/"src"), "-I"+str(tmp/"src/phxbringup")]
        if env.get("X5_SANITIZE") == "1":
            flags += ["-fsanitize=address,undefined", "-fno-sanitize-recover=all"]
        exe = tmp/("boot.exe" if os.name == "nt" else "boot")
        subprocess.run([env.get("CXX","clang++"),*flags,HERE/"startup_replay.cpp","-o",exe],
                       cwd=d, env=env, check=True, timeout=100)
        subprocess.run([exe], input=payload, cwd=d, env=env, check=True, timeout=120)

if __name__ == "__main__":
    run(*(Path(a).resolve() for a in sys.argv[1:]))
