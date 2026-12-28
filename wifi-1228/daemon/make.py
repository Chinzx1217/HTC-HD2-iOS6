r"""make.py [fake]   leo-wifi-dhcp of the phone (cell\calls\daemon\make.py, only read) + wifi_auto.c + wifi_glue.c -> wifi-1228\out\daemon\leo-wifi-dhcp
First the same without the new part: it has to come out as the daemon on the phone (ef442b3d), else nothing is made. Idle, not while out\BUILD.lock is there.
fake: afterwards one more for the emulator, which has no Wi-Fi: it always reads "connected to HD2 WPA2 Test" -> out\fake\leo-wifi-dhcp. Never for a phone."""
import hashlib
import os
import re
import shutil
import sys

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
S, W = os.path.dirname(H), os.path.dirname(os.path.dirname(H))
ON_PHONE = 'ef442b3da8f40ed4'
tool = W + r'\cell\calls\daemon\make.py'
t = open(tool, encoding='utf-8').read()
assert t.count("\nmain()\n") == 1 or t.endswith('\nmain()\n')
t = t[:t.rindex('\nmain()')]
fake = sys.argv[1:] == ['fake']
sys.argv = [tool, S + r'\out\daemon-work']
g = {'__file__': tool, '__name__': 'common_daemon'}
exec(compile(t, tool, 'exec'), g)
if g['buildlock'].held():
    sys.exit('out\\BUILD.lock is there')
src = g['OUT'] + r'\daemon-src'
shutil.rmtree(src, ignore_errors=True)
shutil.copytree(g['KNOWN'][1][0], src)
g['parts'](src)
h = hashlib.sha256(g['build'](src, 'phone', "'brightness.c', 'photos.c', ")).hexdigest()
if not h.startswith(ON_PHONE):
    sys.exit('the daemon of the phone does not come out: %s; nothing made' % h)
print('as on the phone:', h[:16], flush=True)

for n in ('wifi_auto.c', 'wifi_auto.h', 'wifi_glue.c'):
    shutil.copy(H + '\\' + n, src)
p = src + r'\daemon.c'
d = open(p, encoding='utf-8', newline='').read()
for a, b in (('extern void leo_helpers_tick(void)', 'extern void leo_wifi_tick(leo_u64 now); /* wifi_glue.c */\nextern void leo_helpers_tick(void)'),
             ('  leo_photos_tick();\n', '  leo_photos_tick();\n  leo_wifi_tick(now);\n')):
    eol = '\r\n' if '\r\n' in d else '\n'
    a, b = a.replace('\n', eol), b.replace('\n', eol)
    assert d.count(a) == 1, a
    d = d.replace(a, b)
open(p, 'w', encoding='utf-8', newline='').write(d)

# two limits of the common tools: the size (card_wifi.py gives the file new blocks) and the list of libraries
part = g['PART']
line = "sys.argv = [tool, src, out]\n"
assert part.count(line) == 1
g['PART'] = part.replace(line, r'''
a = "text = text.replace(limit, 'LIMIT = 9 * 8192 ')"
assert text.count(a) == 1
text = text.replace(a, """text = text.replace(limit, 'LIMIT = 11 * 8192 ')
libs = "wb.LIBS += ["
assert text.count(libs) == 1
text = text.replace(libs, "wb.LIBS += ['/System/Library/Frameworks/SystemConfiguration.framework/SystemConfiguration', ")""")
''' + line)
b = g['build'](src, 'new', "'brightness.c', 'photos.c', 'wifi_auto.c', 'wifi_glue.c', ")
assert b'nothing put back' in b
os.makedirs(S + r'\out\daemon', exist_ok=True)
open(S + r'\out\daemon\leo-wifi-dhcp', 'wb').write(b)
print('daemon with the saved networks:', len(b), 'bytes, sha256', hashlib.sha256(b).hexdigest())

if fake:
    p = src + r'\wifi_glue.c'
    d = open(p, encoding='utf-8').read()
    a = '\tCFTypeRef d = property("IOS6LeoWiFiController", name);\n'
    assert d.count(a) == 1
    d = d.replace(a, """	if (name[7] == 'S' && name[8] == 't') {
		static const int four = 4;
		CFMutableDictionaryRef made = dictionary();
		put(made, "State", CFNumberCreate(0, NUMBER_INT, &four));
		put(made, "SSID", CFDataCreate(0, (const unsigned char *)"HD2 WPA2 Test", 13));
		return made;
	}
""" + a)
    open(p, 'w', encoding='utf-8', newline='\n').write(d)
    b = g['build'](src, 'fake', "'brightness.c', 'photos.c', 'wifi_auto.c', 'wifi_glue.c', ")
    os.makedirs(S + r'\out\fake', exist_ok=True)
    open(S + r'\out\fake\leo-wifi-dhcp', 'wb').write(b)
    print('made-up one for the emulator:', len(b), 'bytes')
