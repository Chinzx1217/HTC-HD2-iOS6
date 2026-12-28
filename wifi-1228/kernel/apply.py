"""apply.py look|write|undo   (helper "kernel" runs it)   IOS6LeoWiFiNetwork.cpp: with the boot word leo_wifi_media=1 the driver says
"802.11" instead of "Ethernet" when asked for its medium (SIOCGIFMEDIA). Without the word, or with 0, everything is as before.
Why: Settings (Preferences.framework, PSSystemConfigurationDynamicStoreWifiWatcher findKeysAirPortState:) takes the network's name and the switch
only from an interface whose ifm_current says IFM_IEEE80211 (ifm_current & 0xe0 == 0x80). With IFM_ETHER it finds none and the first list says "Off".
Who else asks (read in the programs of the phone's system, not run): see STATE.md."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
F = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS6LeoWiFiNetwork.cpp'
PLACES = [
    (b'#include <libkern/c++/OSObject.h>\n',
     b'#include <libkern/c++/OSObject.h>\n#include <pexpert/pexpert.h>\n'),
    (b'class IOS6LeoWiFiNetwork : public OSObject {\n',
     b'static int leoWifiMedia; /* boot word leo_wifi_media=1: SIOCGIFMEDIA says 802.11, which Settings needs for its first list */\n'
     b'class IOS6LeoWiFiNetwork : public OSObject {\n'),
    (b'm->ifm_current=IFM_ETHER|IFM_AUTO;m->ifm_active=up?(IFM_ETHER|IFM_AUTO):IFM_ETHER;',
     b'm->ifm_current=m->ifm_active=(leoWifiMedia?IFM_IEEE80211:IFM_ETHER)|IFM_AUTO;'),
    (b'  backend=*ops;context=ctx;\n',
     b'  backend=*ops;context=ctx;\n  (void)PE_parse_boot_argn("leo_wifi_media",&leoWifiMedia,sizeof(leoWifiMedia));\n'),
]

if sys.argv[1:] not in (['look'], ['write'], ['undo']):
    sys.exit(__doc__)
with open(F, 'rb') as f:
    b = f.read()
nl = b'\r\n' if b'\r\n' in b else b'\n'
places = [(o.replace(b'\n', nl), n.replace(b'\n', nl)) for o, n in PLACES]
new = all(b.count(n) == 1 for _o, n in places)
old = all(b.count(o) == 1 for o, _n in places) and b'leoWifiMedia' not in b
if new == old:
    sys.exit('STOP: the four places were not found exactly once; nothing written')
print('now:', 'with leo_wifi_media' if new else 'without leo_wifi_media (old)')
if (sys.argv[1] == 'write' and old) or (sys.argv[1] == 'undo' and new):
    out = b
    for o, n in places:
        out = out.replace(o, n) if old else out.replace(n, o)
    with open(F, 'wb') as f:
        f.write(out)
    print('written:', 'with leo_wifi_media' if old else 'old state')
