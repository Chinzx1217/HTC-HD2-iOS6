"""apply.py [check | write [my-lock] | undo [my-lock]]   leo_wifi_calm=1: the Wi-Fi worker looks at the chip less often after a single frame that
the phone sent. For B27. Without the boot word the rhythm is exactly as today. The monitor command `wifi` prints the counters, with or without it."""
import importlib.util
import os
import sys

sys.dont_write_bytecode = True
_h = os.path.dirname(os.path.abspath(__file__))
_s = importlib.util.spec_from_file_location('patch_tool', os.path.dirname(os.path.dirname(_h)) + r'\wheel\apply.py')
_t = importlib.util.module_from_spec(_s)
_s.loader.exec_module(_t)
C, U = _t.A + 'IOS6LeoWiFiController.cpp', _t.A + 'IOS6LeoUSBSerial.cpp'
EDITS = [
    (C, 'static int leoWifiLight; /*', '#include "leo_wifi_calm.h"\nvolatile int ios6leo_wifi_calm; /* boot word leo_wifi_calm=1, leo_wifi_calm.h */\nstatic int leoWifiLight; /*'),
    (C, '  ios6leo_wifi_flow[0]=(uint32_t)fast;\n', '  ios6leo_wifi_flow[0]=(uint32_t)fast;\n'
        '  int calmWish=0;(void)PE_parse_boot_argn("leo_wifi_calm",&calmWish,sizeof(calmWish));ios6leo_wifi_calm=calmWish==1;leo_wifi_calm calm={};\n'),
    (C, '   if(stats.tx_completed!=sentSeen){sentSeen=stats.tx_completed;movingUntil=now(this)+300000000ULL;}\n',
        '   if(ios6leo_wifi_calm&&fast&&link&&!dark&&polled<8){\n'
        '    uint32_t ms=leo_wifi_calm_ms(&calm,now(this),stats.tx_completed,polled);IOSleep(ms?ms:20U);continue;\n'
        '   }\n'
        '   if(stats.tx_completed!=sentSeen){sentSeen=stats.tx_completed;movingUntil=now(this)+300000000ULL;}\n'),
    (U, 'static void wifi_status(void)\n{\n', 'extern "C" volatile uint32_t ios6leo_wifi_flow[7]; /* IOS6LeoWiFiController.cpp */\nextern volatile int ios6leo_wifi_calm;\nstatic void wifi_status(void)\n{\n'),
    (U, ' usb_printf(" scan %s generation=%u networks=%u result=%d\\n",s.scanning?', ' usb_printf(" flow up=%u ms calm=%d fast=%u in=%u (%u KiB) dropped=%u out=%u radio=%u ms looks=%u\\n",(unsigned)uptime_ms(),ios6leo_wifi_calm,\n'
        '  (unsigned)ios6leo_wifi_flow[0],(unsigned)ios6leo_wifi_flow[1],(unsigned)ios6leo_wifi_flow[2],(unsigned)ios6leo_wifi_flow[3],(unsigned)ios6leo_wifi_flow[4],\n'
        '  (unsigned)ios6leo_wifi_flow[5],(unsigned)ios6leo_wifi_flow[6]);\n usb_printf(" scan %s generation=%u networks=%u result=%d\\n",s.scanning?'),
]
_t.H, _t.NEW, _t.MARK, _t.EDITS = _h, ['leo_wifi_calm.h'], (C, b'leo_wifi_calm.h'), EDITS
build = _t.build
if __name__ == '__main__':
    _t.main()
