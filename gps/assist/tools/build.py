"""build.py [test|phone|next|say]   next = the silent library as out\\leo-wifiloc-next.dylib, until it has passed; say = a talking copy for the emulator only, out\\leo-wifiloc-say.dylib.  PC test of leo_wifiloc.c, then /usr/lib/leo-wifiloc.dylib into gps\\assist\\out. Idle; stops while W\\out\\BUILD.lock is there.
Compiler, stub libraries and signature are those of wifi-panel\\tools\\build.py. The library is also compared with locationd: every MobileWiFi
function that locationd imports is either replaced or one of the harmless ones that need no wifid."""
import ctypes
import hashlib
import importlib.util
import os
import re
import struct
import subprocess
import sys
from pathlib import Path

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent.parent
W = HERE.parent.parent
out, log = HERE / 'out', []
what = sys.argv[1:] or ['test', 'phone']
say = ['-DGPS_SAY'] if 'say' in what else []
sys.path.insert(0, str(W / 'hd2-settings' / 'tools'))
import buildlock  # noqa: E402
if buildlock.held():            # passes only for exactly the lock text that was agreed (HD2_LOCK_AGREED)
    sys.exit('out\\BUILD.lock is there')
out.mkdir(exist_ok=True)

if 'test' in what:
    gcc = Path(r'E:\Tools\msys64\ucrt64\bin\gcc.exe')
    env = dict(os.environ, PATH=str(gcc.parent) + ';' + os.environ['SystemRoot'] + r'\system32')
    k = dict(env=env, creationflags=0x40 | 0x08000000)
    exe = out / 'test_wifiloc.exe'
    subprocess.run([gcc, '-std=gnu11', '-O1', '-Wall', '-Wextra', '-Wno-unused-function', '-DLEO_TEST', '-I', HERE / 'test', '-static', '-o', exe, HERE / 'test' / 'test_wifiloc.c'], check=True, **k)
    for arg in ([], ['nodriver'], ['switch']):
        r = subprocess.run([exe, *arg], capture_output=True, text=True, timeout=120, cwd=out, **k)
        print(r.stdout.strip(), '\nexit', r.returncode)
        if r.returncode:
            sys.exit('TEST FAILED')

if 'phone' in what or 'next' in what or say:
    spec = importlib.util.spec_from_file_location('wifi_build', W / 'wifi-panel' / 'tools' / 'build.py')
    wb = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(wb)
    INSTALL, IDENT = '/usr/lib/leo-wifiloc.dylib', 'org.htcleo.wifiloc'
    WIFI = '/System/Library/PrivateFrameworks/MobileWiFi.framework/MobileWiFi'
    IOKIT = '/System/Library/Frameworks/IOKit.framework/Versions/A/IOKit'
    NET = '/System/Library/Frameworks/SystemConfiguration.framework/SystemConfiguration'
    LIBS = ['/usr/lib/libSystem.B.dylib', '/System/Library/Frameworks/CoreFoundation.framework/CoreFoundation', IOKIT, WIFI, NET]
    stubs, obj, unsigned = out / 'stubs', out / 'leo_wifiloc.o', out / 'leo-wifiloc.unsigned'
    stubs.mkdir(exist_ok=True)
    wb.run([wb.LLVM / 'clang.exe', '-target', 'armv7-apple-ios6.0', '-mthumb', '-fPIC', '-fno-stack-protector', '-Os', '-Wall', '-Wextra', '-Werror',
            '-Wno-nullability-completeness', '-Wno-expansion-to-defined', '-std=gnu99', *say, '-isysroot', wb.SDK_HEADERS, '-c', HERE / 'src' / 'leo_wifiloc.c', '-o', obj], log)
    wb.LIBS[:] = LIBS
    exports, _ = wb.load_index()
    wanted = wb.undefined([obj], log)
    missing = [s for s in wanted if s not in exports]
    assert not missing, missing
    per_lib = {LIBS[0]: {'dyld_stub_binder'}}
    for s in wanted:
        per_lib.setdefault(exports[s], set()).add(s)
    wb.run([wb.LD, '-arch', 'armv7', '-dylib', '-ios_version_min', '6.0', '-dead_strip', '-install_name', INSTALL, '-current_version', '1.0.0',
            '-compatibility_version', '1.0.0', *[wb.make_stub(stubs, lib, per_lib[lib], log) for lib in LIBS if lib in per_lib], '-o', unsigned, obj], log)
    data = bytes(wb.legacy.sign_helper(unsigned.read_bytes(), IDENT))
    info = wb.legacy.verify_legacy(data)
    assert info['identifier'] == IDENT and struct.unpack_from('<I', data, 12)[0] == 6
    p = wb.parse(data)
    for sym, ordinal in p['imports']:
        assert p['dylibs'][ordinal - 1] == exports[sym], (sym, ordinal)

    # the table dyld reads: pairs of pointers, one per SWAP line
    swaps = set(re.findall(r'^SWAP(?:_KNOWN)?\(\w+, (\w+)\)', (HERE / 'src' / 'leo_wifiloc.c').read_text(encoding='utf-8'), re.M))
    at, size = 28, 0
    for _ in range(struct.unpack_from('<I', data, 16)[0]):
        cmd, n = struct.unpack_from('<II', data, at)
        if cmd == 1:
            for i in range(struct.unpack_from('<I', data, at + 48)[0]):
                s = at + 56 + 68 * i
                if data[s:s + 16].rstrip(b'\0') == b'__interpose':
                    assert data[s + 16:s + 32].rstrip(b'\0') == b'__DATA'
                    size = struct.unpack_from('<I', data, s + 36)[0]
        at += n
    assert size == 8 * len(swaps), (size, len(swaps))
    locationd = HERE / 'private' / 'usr__libexec__locationd'
    raw = locationd.read_bytes()
    uses = {x.decode() for x in re.findall(rb'\0_(WiFi(?:Device|Manager|Network)\w+)(?=\0)', raw)}
    net = {x.decode() for x in re.findall(rb'\0_(SCNetworkReachability\w+)(?=\0)', raw)}
    assert net - swaps == {'SCNetworkReachabilityCreateWithAddress'}, net - swaps
    keep = {'WiFiNetworkCreate', 'WiFiNetworkGetProperty', 'WiFiNetworkGetTypeID'}
    assert uses and not uses - swaps - keep, uses - swaps - keep
    print('locationd uses %d MobileWiFi functions, %d replaced, kept: %s' % (len(uses), len(uses & swaps), ' '.join(sorted(uses & keep))))
    name = 'leo-wifiloc-say.dylib' if say else 'leo-wifiloc-next.dylib' if 'next' in what else 'leo-wifiloc.dylib'
    (out / name).write_bytes(data)
    print(name + ': %d bytes, sha256 %s' % (len(data), hashlib.sha256(data).hexdigest()))
