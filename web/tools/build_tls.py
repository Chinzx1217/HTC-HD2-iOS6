"""build_tls.py   Mbed TLS 3.6.8 (Apache-2.0, unchanged source) for armv7 / iOS 6 -> out\\tls\\libhd2tls.a. Idle priority.
Every symbol left open is looked up in the phone's own iOS 6 cache. Users of the library: -I tls, -I <mbedtls>/include and
-DMBEDTLS_CONFIG_FILE="<hd2_mbedtls_config.h>" (needed also for their own files), link with -dead_strip."""
import ctypes
import subprocess
import sys
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
k = ctypes.windll.kernel32
k.GetCurrentProcess.restype = ctypes.c_void_p
k.SetPriorityClass(ctypes.c_void_p(k.GetCurrentProcess()), 0x40)
sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(HERE.parent / 'wifi-panel' / 'tools'))
import build as wb  # noqa: E402
M = HERE / 'dl' / 'mbedtls-3.6.8'
P = M / '3rdparty' / 'p256-m'
OUT = HERE / 'out' / 'tls'
FLAGS = ['-target', 'armv7-apple-ios6.0', '-mcpu=cortex-a8', '-mfpu=neon', '-mfloat-abi=softfp', '-fPIC', '-fno-stack-protector', '-std=c99', '-Wall',
         '-Wno-incompatible-sysroot', '-fvisibility=hidden', '-isysroot', wb.SDK_HEADERS, '-I', HERE / 'tls', '-I', M / 'include', '-I', M / 'library',
         '-I', P, '-I', P / 'p256-m', '-DMBEDTLS_CONFIG_FILE=<hd2_mbedtls_config.h>', '-ffile-prefix-map=%s=mbedtls' % M, '-ffile-prefix-map=%s=web' % HERE]
HOT = {'bignum_core', 'bignum', 'bignum_mod_raw', 'ecp', 'ecp_curves', 'p256-m', 'chacha20', 'poly1305', 'aes', 'gcm', 'sha256', 'sha512'}


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    src = sorted((M / 'library').glob('*.c')) + [P / 'p256-m_driver_entrypoints.c', P / 'p256-m' / 'p256-m.c', HERE / 'tls' / 'hd2_port.c']
    log = []

    def one(p):
        o = OUT / (p.stem + '.o')
        wb.run([wb.LLVM / 'clang.exe', *FLAGS, *(['-marm', '-O2'] if p.stem in HOT else ['-mthumb', '-Os']), '-c', p, '-o', o], log)
        return o
    with ThreadPoolExecutor(3) as pool:
        objs = list(pool.map(one, src))
    lib = OUT / 'libhd2tls.a'
    lib.unlink(missing_ok=True)
    wb.run([wb.LLVM / 'llvm-ar.exe', '--format=darwin', 'rcs', lib, *objs], log)
    exports, _ = wb.load_index()
    miss = [s for s in wb.undefined(objs, log) if s not in exports]
    print('needs from iOS 6:', *[s for s in wb.undefined(objs, log) if s in exports])
    print('missing:', miss)
    out = subprocess.run([str(wb.LLVM / 'llvm-size.exe'), '-t', str(lib)], capture_output=True, text=True).stdout.splitlines()
    print(out[0], out[-1], lib.stat().st_size, sep='\n')
    sys.exit(bool(miss))


if __name__ == '__main__':
    main()
