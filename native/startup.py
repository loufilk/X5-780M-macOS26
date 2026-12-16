"""Host-only startup client checks. The target executable is never invoked."""
import os
from pathlib import Path
import subprocess
import sys
import tempfile
from pins import ROOT, HERE, check, images

def host(archive, base):
    check(archive)
    from build_startup import stage_abi
    data = b"".join(data for _, _, data in images(archive))
    root = ROOT / "build"
    root.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=root) as d:
        env = dict(os.environ, TEMP=d, TMP=d, TMPDIR=d, ASAN_OPTIONS="detect_leaks=0")
        flags = ["-std=c++17", "-Wall", "-Wextra", "-Werror", "-O1", "-I"+str(ROOT)]
        if env.get("X5_SANITIZE") == "1":
            flags.extend(["-fsanitize=address,undefined", "-fno-sanitize-recover=all"])
        libs = ["-lbcrypt"] if os.name == "nt" else ([] if sys.platform == "darwin" else ["-lcrypto"])
        flags.append("-I"+str(stage_abi(base,Path(d))))
        for source in ["test_images", "test_startup", "test_pattern", "test_boot_report"]:
            exe = Path(d) / (source + (".exe" if os.name == "nt" else ""))
            subprocess.run([env.get("CXX", "clang++"), *flags, HERE/(source+".cpp"),
                            *libs, "-o", exe], cwd=d, env=env, check=True, timeout=100)
            if source == "test_boot_report":
                from test_first_failure import check_reports
                report = subprocess.run([exe], input=data, cwd=d, env=env, capture_output=True, check=True, timeout=90)
                check_reports(report.stdout, report.stderr)
            else:
                subprocess.run([exe], input=data, cwd=d, env=env, check=True, timeout=60)

if __name__ == "__main__":
    host(Path(sys.argv[1]), Path(sys.argv[2]))
