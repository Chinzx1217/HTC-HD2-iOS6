"""apply.py [check | write [my-lock] | undo [my-lock]]   leo_sb_least=N: the standby saving never goes below N, whatever the settings page or the
crash guard (daemon-src trial.c, sets it to off after a bad end) asks. 15 = pollers rest, 31 = also no 1024 Hz tick, 63 = also 384 MHz (voltage untouched).
Same steps as the page's Low, Medium, High; they work only while the screen is dark (the USB step also when lit with the cable out).
Without the word: as before. With it the page's Off reads back as the least level. NOT built, NOT tested (30 Dec)."""
import importlib.util
import os
import sys

sys.dont_write_bytecode = True
_h = os.path.dirname(os.path.abspath(__file__))
_s = importlib.util.spec_from_file_location('patch_tool', os.path.dirname(os.path.dirname(_h)) + r'\wheel\apply.py')
_t = importlib.util.module_from_spec(_s)
_s.loader.exec_module(_t)
C = _t.A + 'IOS6LeoStandby.h'
EDITS = [
    (C, 'static void leo_sb_set(uint32_t mask)\n{\n mask&=LEO_SB_ALL;\n',
     'static uint32_t leoSbLeast;                        /* leo_sb_least=15|31|63: the page and the crash guard never go below */\n'
     'static void leo_sb_set(uint32_t mask)\n{\n mask&=LEO_SB_ALL;mask|=leoSbLeast;\n'),
    (C, ' leoSbLock=IOLockAlloc();\n if(leoSbLock)leo_sb_set(mask);\n',
     ' value=0;if(PE_parse_boot_argn("leo_sb_least",&value,sizeof(value))&&(value==15U||value==31U||value==63U))leoSbLeast=value;\n'
     ' leoSbLock=IOLockAlloc();\n if(leoSbLock)leo_sb_set(mask);\n'),
]
_t.H, _t.NEW, _t.MARK, _t.EDITS = _h, [], (C, b'leo_sb_least'), EDITS
build = _t.build
if __name__ == '__main__':
    _t.main()
