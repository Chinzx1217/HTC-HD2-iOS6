"""apply.py look|check|write|undo   (helper "kernel" runs write and undo)   Boot word leo_wifi_light=1 (default 0 = nothing changes).
IOS6LeoWiFiController.cpp
  - while joined, joining, or while Bluetooth sound plays a search is one pass (about 7 s) instead of two (about 15 s)
  - joined AND Bluetooth sound plays: no search at all, whoever asks gets the present list at once
  - link-down events that come during our own search no longer count for "radio restarted after false link-down events"
IOS6LeoBluetooth.cpp
  - ios6leo_bt_sound(): 1 while at least 8000 bytes in 1 to 3 s went to the chip during the last 4 s (sound is 10 to 40 kB/s); only counts
check: compiles patched copies in a temporary folder (two files, Idle), writes nothing."""
import ctypes
import os
import subprocess
import sys
import tempfile

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
WIFI, BT = 'IOS6LeoWiFiController.cpp', 'IOS6LeoBluetooth.cpp'
PLACES = [
    (WIFI, 'extern "C" int ios6leo_display_is_dark(void);\n',
     'extern "C" int ios6leo_display_is_dark(void);\nextern "C" int ios6leo_bt_sound(void); /* IOS6LeoBluetooth.cpp */\n'
     'static int leoWifiLight; /* boot word leo_wifi_light=1: short searches while joined, none during Bluetooth sound */\n'),
    (WIFI, '  if(!scanPass){scanPass=1;scanPhase=1;scanWaits=0;scanFinish(1);return;}\n',
     '  if(leoWifiLight==1&&!scanPass&&scanHeard){\n'
     '   leo_wifi_session_stats s={};(void)leo_wifi_session_snapshot(session,&s,0);\n'
     '   if(s.link_up||s.association||ios6leo_bt_sound()){scanFinish(0);return;}\n'
     '  }\n'
     '  if(!scanPass){scanPass=1;scanPhase=1;scanWaits=0;scanFinish(1);return;}\n'),
    (WIFI, '   if(!scanPass&&!scanMode&&!scanWaits)scanCounters(t);\n',
     '   if(!scanPass&&!scanMode&&!scanWaits)scanCounters(t);\n'
     '   if(leoWifiLight==1&&!scanPass&&!scanMode&&!scanWaits&&scanCount&&ios6leo_bt_sound()){\n'
     '     (void)leo_wifi_session_snapshot(session,&s,0);if(s.link_up){scanFinish(0);return;}\n'
     '   }\n'),
    (WIFI, '  int holdLink=1;(void)PE_parse_boot_argn("leo_wifi_hold",',
     '   (void)PE_parse_boot_argn("leo_wifi_light",&leoWifiLight,sizeof(leoWifiLight));\n'
     '  int holdLink=1;(void)PE_parse_boot_argn("leo_wifi_hold",'),
    (WIFI, 'leo_wifi_false_downs(&shortLinks,link,stats.hold_kept,', 'leo_wifi_false_downs(&shortLinks,link&&!(leoWifiLight==1&&scanPhase),stats.hold_kept,'),
    (BT, '/* Ring to the client. */\n',
     '/* SOUND BEGIN  Is sound on its way to a Bluetooth device? For the Wi-Fi driver, same antenna. */\n'
     'static volatile uint32_t btSoundMs;static uint32_t btWinMs,btWinTx;\n'
     'static void bt_meter(void){\n'
     ' uint32_t t=(uint32_t)(now()/1000000ULL),d=t-btWinMs;if(d<1000U)return;\n'
     ' if(d<3000U&&btStatTx-btWinTx>=8000U)btSoundMs=t?t:1U;\n'
     ' btWinMs=t;btWinTx=btStatTx;\n'
     '}\n'
     'extern "C" int ios6leo_bt_sound(void){uint32_t at=btSoundMs;return at&&btPower&&(uint32_t)(now()/1000000ULL)-at<4000U;}\n'
     '/* SOUND END */\n'
     '/* Ring to the client. */\n'),
    (BT, 'if(btChunkPos>=btChunkLen){btStatTx+=btChunkLen;btChunkLen=btChunkPos=0;}', 'if(btChunkPos>=btChunkLen){btStatTx+=btChunkLen;btChunkLen=btChunkPos=0;bt_meter();}'),
]


def state():
    data, on, off = {}, 0, 0
    for n in (WIFI, BT):
        with open(A + n, 'rb') as f:
            data[n] = f.read()
    for n, o, p in PLACES:
        e = '\r\n' if b'\r\n' in data[n] else '\n'
        o, p = (x.replace('\n', e).encode() for x in (o, p))
        on += data[n].count(p) == 1
        off += data[n].count(o) == 1 and data[n].count(p) == 0
        if data[n].count(o) != 1:
            print('place found', data[n].count(o), 'times:', o[:80])
    if (on, off) not in ((len(PLACES), 0), (0, len(PLACES))):
        sys.exit('STOP: not all places found exactly once; nothing written (%d new, %d old)' % (on, off))
    return data, bool(on)


def change(data, back):
    out = dict(data)
    for n, o, p in PLACES:
        e = '\r\n' if b'\r\n' in data[n] else '\n'
        o, p = (x.replace('\n', e).encode() for x in (o, p))
        out[n] = out[n].replace(p, o) if back else out[n].replace(o, p)
    return out


def check(data):
    with open(W + r'\memory\syntax.py', encoding='utf-8') as f:
        text = f.read().split('\nbad = 0\n')[0]
    s = {'__file__': W + r'\memory\syntax.py', '__name__': 'syntax'}
    exec(compile(text, 'syntax.py', 'exec'), s)
    with tempfile.TemporaryDirectory(prefix='leo-light-') as d:
        for n, b in data.items():
            with open(d + '\\' + n, 'wb') as f:
                f.write(b)
            r = subprocess.run([s['CLANG'] + 'clang++.exe', *s['COMMON'], *s['idents']('iokit'), '-I', d, *s['includes']('iokit'), '-iquote', A,
                                '-include', 'meta_features.h', '-DDRIVER_PRIVATE', '-DIOMATCHDEBUG=1', '-DIOALLOCDEBUG=1', '-DIOASSERT=0',
                                '-std=gnu++98', '-fapple-kext', '-fno-rtti', '-fno-exceptions', d + '\\' + n],
                               capture_output=True, text=True, errors='replace', cwd=A, creationflags=0x40)
            print(n, 'FAILED' if r.returncode else 'compiles', r.stderr[:3000])
            if r.returncode:
                sys.exit(1)


if __name__ == '__main__':
    if sys.argv[1:] not in (['look'], ['check'], ['write'], ['undo']):
        sys.exit(__doc__)
    data, new = state()
    print('now:', 'with leo_wifi_light' if new else 'without leo_wifi_light')
    if not new:
        assert change(change(data, False), True) == data
        print('undo gives back both files byte for byte')
    if sys.argv[1] == 'check':
        check(data if new else change(data, False))
    if (sys.argv[1] == 'write' and not new) or (sys.argv[1] == 'undo' and new):
        for n, b in change(data, new).items():
            with open(A + n, 'wb') as f:
                f.write(b)
        print('UNDONE' if new else 'WRITTEN')