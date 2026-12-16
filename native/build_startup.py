"""Link a local x86_64 Darwin executable using the pinned user client interface."""
from pathlib import Path
import hashlib
import json
import os
import struct
import subprocess
import sys
import tempfile
from pins import HERE, ROOT

def stage_abi(base, dst):
    expected = json.loads((HERE/"replay.json").read_text())
    for rel in ("src/phxbringup/PhxNativeABI.h", "src/amd/phx_topology.h"):
        out = dst/rel
        out.parent.mkdir(exist_ok=True, parents=True)
        data = (base/rel).read_bytes().replace(b"\r\n", b"\n")
        if hashlib.sha256(data).hexdigest() != expected[rel]:
            raise ValueError("unrecognized ABI dependency")
        out.write_bytes(data)
    return dst/"src/phxbringup"

def link(base, sdk, dest, name):
    dest.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=dest) as d:
        folder = Path(d)
        env = dict(os.environ, TEMP=d, TMP=d, TMPDIR=d)
        def run(*args):
            return subprocess.check_output(args, cwd=d, env=env, timeout=120, text=True)
        inc = stage_abi(base, folder)
        cc = env.get("CXX", "clang++")
        run(cc, "-target", "x86_64-apple-macos26.0", "-isysroot", sdk,
            "-std=c++17", "-fno-exceptions", "-fno-rtti", "-Wall", "-Wextra", "-Werror",
            "-O2", "-I"+str(ROOT), "-I"+str(inc), "-c", HERE/(name+".cpp"), "-o", "client.o")
        run(env.get("LD64","ld64.lld.exe" if os.name=="nt" else "ld64.lld"), "-arch", "x86_64", "-platform_version", "macos", "26.0", "26.1",
            "-syslibroot", sdk, "-L"+str(sdk/"usr/lib"), "-F"+str(sdk/"System/Library/Frameworks"),
            "-framework", "IOKit", "-framework", "CoreFoundation", "-lSystem", "client.o", "-o", name)
        exe = folder/name
        magic, arch, _, kind = struct.unpack_from("<4I", exe.read_bytes())
        if (magic, arch, kind) != (0xfeedfacf, 0x1000007, 2):
            raise ValueError("target architecture")
        imports = set(run(env.get("LLVM_NM","llvm-nm"),"-ju",exe).splitlines())
        need = {"_IOServiceGetMatchingServices", "_IOServiceOpen", "_IOConnectCallMethod",
                "_IORegistryEntryGetRegistryEntryID", "_geteuid", "_IOServiceClose"}
        if name=="X5Boot":
            need.update({"_CC_SHA256","_openat"})
        elif name=="X5Ring":
            need.update({"_IOConnectMapMemory64","_IOConnectUnmapMemory64"})
        else:
            raise ValueError("unexpected diagnostic")
        if need - imports:
            raise ValueError("missing imports "+repr(sorted(need-imports)))
        if imports & {"_system", "_fork", "_popen", "_execve", "_posix_spawn"}:
            raise ValueError("external helper dependency")
        exe.replace(dest/name)
    print("Linked",name,"x86_64 macOS 26, verified imports")

def build(base, sdk, dest):
    for name in ("X5Boot","X5Ring"):
        link(base,sdk,dest,name)

if __name__ == "__main__":
    build(*(Path(arg).resolve() for arg in sys.argv[1:]))
