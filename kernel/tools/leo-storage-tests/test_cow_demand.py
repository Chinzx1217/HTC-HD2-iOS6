"""Compile real COW, cache, FAT map and extracted root I/O body.
Only unavailable IOKit descriptors, physical media, locks/logging/completion are
host substitutes. Does not measure physical SD latency, IRQ/cache faults or FPS.
"""
from pathlib import Path
import os
import subprocess
import tempfile
import sys
ROOT = Path(__file__).resolve().parents[2]
PLATFORM = ROOT / 'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'

def routine(source, signature):
    start = source.index(signature)
    at = source.index('{', start)
    depth = 1
    end = at + 1
    while depth:
        depth += (source[end] == '{') - (source[end] == '}')
        end += 1
    return source[start:end] + '\n'

def main():
    output = Path(tempfile.mkdtemp(prefix='leo-cow-demand-'))
    source = (PLATFORM / 'IOS7LeoHFSFile.cpp').read_text()
    signatures = ['int IOS7LeoHFSFile::readCowBase(', 'int IOS7LeoHFSFile::readImageBase(',
                  'int IOS7LeoHFSFile::readImageBaseRun(', 'IOReturn IOS7LeoHFSFile::readImage(',
                  'static IOReturn cowResult(', 'IOReturn IOS7LeoHFSFile::doAsyncReadWrite(']
    (output / 'wrapper_actual.h').write_text('#include "wrapper_fixture.h"\n' + ''.join(routine(source, s) for s in signatures))
    cc = os.environ.get('CC', '/Applications/Xcode.app/Contents/Developer/Toolchains/XcodeDefault.xctoolchain/usr/bin/clang')
    cxx = os.environ.get('CXX', '/Applications/Xcode.app/Contents/Developer/Toolchains/XcodeDefault.xctoolchain/usr/bin/clang++')
    sdk = subprocess.check_output(['xcrun', '--show-sdk-path'], text=True).strip()
    flags = ['-Wall', '-Wextra', '-Werror', '-fsanitize=address,undefined', '-isysroot', sdk, '-I', str(PLATFORM)]
    objects = []
    for name in ['leo_cow', 'fat_locator']:
        obj = output / (name + '.o')
        subprocess.run([cc, '-std=c99', *flags, '-c', str(PLATFORM / (name + '.c')), '-o', str(obj)], check=True)
        objects.append(str(obj))
    subprocess.run([cxx, '-std=c++11', *flags, '-I', str(output), '-I', str(Path(__file__).parent),
                    str(Path(__file__).with_name('cow_demand_test.cpp')), *objects, '-o', str(output / 'cow_demand_test')], check=True)
    print('Host artifacts:', output, flush=True)
    return subprocess.run([str(output / 'cow_demand_test'), *sys.argv[1:]]).returncode
if __name__ == '__main__':
    sys.exit(main())
