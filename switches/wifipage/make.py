"""make.py   the Wi-Fi page of Settings (wifi-panel\\next\\src, unchanged) with one difference: its switch is no longer known to Settings alone, but
kept as the state of the system-wide notification org.htcleo.wifi.off, which the quick switches beside the app switcher use too. Without them it
behaves as before. Output: wifipage\\out\\panel-iokit\\HD2WiFiSettings.bundle, for wifi-panel\\next\\tools\\card_wifipage.py with HD2_PAGE. Idle."""
import ctypes
import json
import sys
from pathlib import Path

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
HERE = Path(__file__).resolve().parent
W = HERE.parents[1]
SRC, TOOL = W / 'wifi-panel' / 'next' / 'src', W / 'wifi-panel' / 'next' / 'tools' / 'build.py'

EDITS = [
    (' * The driver has no "radio off": the Wi-Fi switch is kept in this process\n', ' * The driver has no "radio off": the Wi-Fi switch is the state of a notification, shared with the quick switches\n'),
    ('#include <string.h>\n', '#include <notify.h>\n#include <string.h>\n'),
    ("	int switched_off;                  /* the panel's switch (process lifetime only) */\n", "	int switched_off;                  /* the switch, when the shared state cannot be had */\n"),
    ('static hd2_port service(void) {\n', '''/* 1 = switched off, 2 = switched on although the plane is on. The state lives as long as somebody listens: SpringBoard with leo-switches.dylib, or this process */
#define WIFI_OFF_STATE "org.htcleo.wifi.off"
static int off_token(void) {
	static int token = -1, asked;
	if (!asked++ && notify_register_check(WIFI_OFF_STATE, &token)) token = -1;
	return token;
}

/* Airplane mode, from the file that Apple's own switch writes */
extern const void *SCPreferencesCreate(CFAllocatorRef allocator, CFStringRef name, CFStringRef file);
extern CFTypeRef SCPreferencesGetValue(const void *preferences, CFStringRef key);
extern void SCPreferencesSynchronize(const void *preferences);
static int plane(void) {
	static const void *radios;
	if (!radios) radios = SCPreferencesCreate(0, CFSTR("HD2WiFiSettings"), CFSTR("com.apple.radios.plist"));
	else SCPreferencesSynchronize(radios);
	CFTypeRef v = radios ? SCPreferencesGetValue(radios, CFSTR("AirplaneMode")) : 0;
	return v && CFGetTypeID(v) == CFBooleanGetTypeID() && CFBooleanGetValue(v);
}

static void set_state(int state) {
	int token = off_token();
	t.switched_off = state;
	if (token >= 0) { (void)notify_set_state(token, (uint64_t)state); (void)notify_post(WIFI_OFF_STATE); }
}

static void set_off(int off) { set_state(off ? 1 : plane() ? 2 : 0); }

/* airplane mode leaves the network: that is off too, until somebody joins or switches on by hand (2) */
static CFDictionaryRef copy_dictionary(CFStringRef key);
static int get_number(CFDictionaryRef d, CFStringRef key, int32_t *out);
static int is_off(void) {
	uint64_t state = 0;
	int32_t driver = K_IDLE;
	int token = off_token();
	if (token < 0 || notify_get_state(token, &state)) state = (uint64_t)t.switched_off;
	if (state == 1) return 1;
	if (!plane()) { if (state) set_state(0); return 0; }
	if (state == 2) return 0;
	CFDictionaryRef d = copy_dictionary(CFSTR("HD2WiFiStatus"));
	if (d) { (void)get_number(d, CFSTR("State"), &driver); CFRelease(d); }
	return driver != K_JOINING && driver != K_CONNECTED;
}

static hd2_port service(void) {
'''),
    ('out->power = !t.switched_off;', 'out->power = !is_off();'),
    ('	if (t.switched_off) return 0;\n', '	if (is_off()) return 0;\n'),
    ('	if (t.switched_off) return HD2WIFI_ERR_UNAVAILABLE;\n', '	if (is_off()) return HD2WIFI_ERR_UNAVAILABLE;\n'),
    ('t.join_attempt0 = (uint32_t)attempt; t.switched_off = 0;\n', 't.join_attempt0 = (uint32_t)attempt; set_off(0);\n'),
    ('	if (!t.switched_off && hd2wifi_transport_status', '	if (!is_off() && hd2wifi_transport_status'),
    ('	if (!on) { t.switched_off = 1; return', '	if (!on) { set_off(1); return'),
    ('	t.switched_off = 0;\n	/* back on', '	set_off(0);\n	/* back on'),
]
name = 'hd2wifi_transport_iokit.c'
text = (SRC / name).read_text(encoding='utf-8')
for a, b in EDITS:
    assert text.count(a) == 1, a
    text = text.replace(a, b)
(HERE / 'made').mkdir(exist_ok=True)
(HERE / 'made' / name).write_text(text, encoding='utf-8', newline='\n')

build = TOOL.read_text(encoding='utf-8')
for a, b in (("backend, src = ", "OUT = Path(%r)\nb['PANEL'] = OUT\nbackend, src = " % str(HERE)),
             ("[src / x for x in (", "[(OUT / 'made' if x.startswith('hd2wifi_transport') else src) / x for x in (")):
    assert build.count(a) == 1, a
    build = build.replace(a, b)
sys.argv = [str(TOOL), 'iokit']
exec(compile(build, str(TOOL), 'exec'), {'__file__': str(TOOL), '__name__': 'page_build'})
report = json.loads((HERE / 'out' / 'panel-iokit' / 'BUILD.json').read_text())
assert {'_notify_set_state', '_notify_get_state', '_notify_register_check', '_notify_post'} <= set(report['binary']['imports'])
print('HD2WiFiSettings: sha256', report['binary']['sha256'])
