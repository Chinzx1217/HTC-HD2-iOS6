"""build.py [--emu]   out\\leo-weather for the phone (armv7, iOS 6.0, ad-hoc signed).
--emu: out\\leo-weather-emu, the same program with recorded answers inside instead of the network (test\\recorded), for the emulator only.
Compiler, linker, stub libraries and signer are the ones of the Wi-Fi panel (wifi-panel\\tools\\build.py). Idle priority."""
import ctypes
import hashlib
import json
import struct
import sys
from pathlib import Path

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
H = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(H.parent / 'wifi-panel' / 'tools'))
import build as wb  # noqa: E402

emu = '--emu' in sys.argv
out = H / 'out'
work = out / ('obj-emu' if emu else 'obj')
work.mkdir(parents=True, exist_ok=True)
LIMIT = 4 * 8192                                      # the blocks that /usr/libexec/ftp-proxy has in the image

flags = []
if emu:
    def body(start):
        f = sorted((H / 'test' / 'recorded').glob(start))[0]
        return f.read_bytes().split(b'\n', 1)[1]

    def c(b):
        return '"' + ''.join(chr(x) if 32 <= x < 127 and x not in b'"\\?' else '\\%03o' % x for x in b) + '"'
    names = {i: body('geocoding-api_v1_get_id=%d_language=en*' % i) for i in (1850147, 5128581, 5341145, 2988507)}
    text = 'static const char weather_answer[] = %s;\nstatic const struct { unsigned id; const char *text; } name_answer[] = {\n' % c(body('api_v1_forecast_latitude=35.69_*'))
    text += ''.join(' { %d, %s },\n' % (i, c(b)) for i, b in names.items()) + '};\n'
    found = [f for f in sorted((H / 'test' / 'recorded').glob('geocoding-api_v1_search*')) if b'"id":2988507,' in f.read_bytes()]
    text += 'static const char search_answer[] = %s;\n' % c(found[0].read_bytes().split(b'\n', 1)[1])
    (work / 'recorded.h').write_text(text, newline='\n')
    flags = ['-DLEO_RECORDED', '-I', work]

log, objects = [], []
for name in ('core.c', 'main.c'):
    o = work / (name + '.o')
    wb.run([wb.LLVM / 'clang.exe', '-target', 'armv7-apple-ios6.0', '-isysroot', wb.SDK_HEADERS, '-marm', '-std=gnu11', '-fPIE', '-fstack-protector-strong',
            '-Oz', '-Wall', '-Wextra', '-Wshadow', '-Werror', *flags, '-c', H / 'src' / name, '-o', o], log)
    objects.append(o)
exports, _ = wb.load_index()
wanted = wb.undefined(objects, log)
missing = [s for s in wanted if s not in exports]
assert not missing, missing
per_lib = {wb.LIBS[0]: {'dyld_stub_binder'}}
for s in wanted:
    per_lib.setdefault(exports[s], set()).add(s)
libs = [wb.make_stub(work, lib, per_lib[lib], log) for lib in wb.LIBS if lib in per_lib]
unsigned = work / 'unsigned'
wb.run([wb.LD, '-arch', 'armv7', '-ios_version_min', '6.0', '-pie', '-no_encryption', '-x', '-dead_strip', '-e', '_leo_weather_start', '-headerpad', '0x200', '-o', unsigned] + objects + libs, log)
signer = (H.parent / 'wifi-panel' / 'tools' / 'build_dhcpd.py').read_text(encoding='utf-8')     # its sign(), without its main()
assert signer.count('\nmain()\n') == 1
sign = {'__file__': str(H.parent / 'wifi-panel' / 'tools' / 'build_dhcpd.py'), '__name__': 'build_dhcpd'}
exec(compile(signer.replace('\nmain()\n', '\n'), 'build_dhcpd.py', 'exec'), sign)
sign.update(IDENT=b'org.htcleo.weather\0', ENTITLEMENTS={})
data, _ = sign['sign'](unsigned.read_bytes())
info = wb.legacy.verify_legacy(data)
p = wb.parse(data)
assert info['identifier'] == 'org.htcleo.weather' and p['dylibs'] == [wb.LIBS[0]]
assert struct.unpack_from('<I', data, 24)[0] & 0x200000, 'PIE required'
for sym, ordinal in p['imports']:
    assert p['dylibs'][ordinal - 1] == exports[sym], sym
assert emu or len(data) <= LIMIT, len(data)
target = out / ('leo-weather-emu' if emu else 'leo-weather')
target.write_bytes(data)
print('%s: %d bytes (%d allowed), sha256 %s, cdhash %s' % (target.name, len(data), LIMIT, hashlib.sha256(data).hexdigest(), hashlib.sha1(info['blobs'][0]).hexdigest()))
print('load commands', json.dumps(wb.summary(data)['load_commands']))
print('imports', ' '.join(sorted(s for s, _ in p['imports'])))
