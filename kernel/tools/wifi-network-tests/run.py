#!/usr/bin/env python3
"""Build/run the ACTUAL BSD adapter source with host KPI mocks and sanitizers."""
import os
from pathlib import Path
import subprocess
HERE=Path(__file__).resolve().parent
build=HERE/".build"
build.mkdir(exist_ok=True)
binary=build/"test_native_bsd"
command=["clang++","-std=c++17","-O1","-g","-fsanitize=address,undefined",
 "-fno-omit-frame-pointer","-Wall","-Wextra","-Werror","-I"+str(HERE),
 "-I"+str(HERE/"bsd-include"),str(HERE/"test_native_bsd.cpp"),"-o",str(binary)]
subprocess.run(command,cwd=HERE,check=True,timeout=60)
environment=dict(os.environ)
environment["ASAN_OPTIONS"]="halt_on_error=1"
environment["UBSAN_OPTIONS"]="halt_on_error=1:print_stacktrace=1"
subprocess.run([str(binary)],cwd=HERE,env=environment,check=True,timeout=30)
