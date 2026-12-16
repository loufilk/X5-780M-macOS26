"""Host-only startup client checks. The target executable is never invoked."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from pins import ROOT, HERE, check, images

def host(archive, base):
    check(archive)
    import json, hashlib
    abi = "src/phxbringup/PhxNativeABI.h"
    content = (base / abi).read_bytes().replace(b"\r\n", b"\n")
    if hashlib.sha256(content).hexdigest() != json.loads((HERE/"replay.json").read_text())[abi]:
        raise ValueError("unrecognized user-client ABI")
    data = b"".join(data for _, _, data in images(archive))
    root = ROOT / "build"
    root.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=root) as d:
        env = dict(os.environ, TEMP=d, TMP=d, TMPDIR=d, ASAN_OPTIONS="detect_leaks=0")
        flags = ["-std=c++17", "-Wall", "-Wextra", "-Werror", "-O1", "-I"+str(ROOT)]
        if env.get("X5_SANITIZE") == "1":
            flags.extend(["-fsanitize=address,undefined", "-fno-sanitize-recover=all"])
        libs = ["-lbcrypt"] if os.name == "nt" else ([] if sys.platform == "darwin" else ["-lcrypto"])
        for rel in (abi, "src/amd/phx_topology.h"):
            out = Path(d) / rel
            out.parent.mkdir(exist_ok=True, parents=True)
            payload = (base/rel).read_bytes().replace(b"\r\n", b"\n")
            if hashlib.sha256(payload).hexdigest() != json.loads((HERE/"replay.json").read_text())[rel]:
                raise ValueError("unrecognized ABI dependency")
            out.write_bytes(payload)
        flags.append("-I"+str((Path(d)/abi).parent))
        for source in ["test_images", "test_startup"]:
            exe = Path(d) / (source + (".exe" if os.name == "nt" else ""))
            subprocess.run([env.get("CXX", "clang++"), *flags, HERE/(source+".cpp"),
                            *libs, "-o", exe], cwd=d, env=env, check=True, timeout=100)
            subprocess.run([exe], input=data, cwd=d, env=env, check=True, timeout=60)

if __name__ == "__main__":
    host(Path(sys.argv[1]), Path(sys.argv[2]))
