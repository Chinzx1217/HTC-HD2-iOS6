#!/usr/bin/env python3
"""Actual C daemon/policy host control flow; mocks never execute real ipconfig."""
from pathlib import Path
import os,subprocess
HERE=Path(__file__).resolve().parent
build=HERE/".build";build.mkdir(exist_ok=True)
binary=build/"test_host"
subprocess.run(["clang","-std=c11","-O1","-g","-fsanitize=address,undefined","-fno-omit-frame-pointer",
 "-Wall","-Wextra","-Werror",str(HERE/"test_host.c"),"-o",str(binary)],check=True,timeout=60)
env=dict(os.environ);env["ASAN_OPTIONS"]="halt_on_error=1";env["UBSAN_OPTIONS"]="halt_on_error=1:print_stacktrace=1"
subprocess.run([str(binary)],check=True,env=env,timeout=30)

# Exercise the actual kernel header, independently of the daemon mock.
integrity=build/"test_integrity"
subprocess.run(["clang","-std=c11","-O1","-g","-fsanitize=address,undefined","-fno-omit-frame-pointer",
 "-Wall","-Wextra","-Werror",str(HERE/"test_integrity.c"),"-o",str(integrity)],check=True,timeout=60)
subprocess.run([str(integrity)],check=True,env=env,timeout=30)
