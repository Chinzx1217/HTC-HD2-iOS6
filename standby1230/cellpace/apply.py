"""apply.py [check | write [my-lock] | undo [my-lock]]   leo_cell_dark=1: mobile data joined, screen dark, no packet for 30 s: the data channel is looked at
5 times a second instead of 25. The first packet brings the old pace back; an order or an outgoing packet wakes the thread at once as before.
Calls and SMS keep their own time (call_step, cell_step; cell_nap takes the shortest). Without the word: as before.
Price: the first incoming packet after 30 quiet seconds can wait up to 0.2 s. NOT built, NOT tested (30 Dec)."""
import importlib.util
import os
import sys

sys.dont_write_bytecode = True
_h = os.path.dirname(os.path.abspath(__file__))
_s = importlib.util.spec_from_file_location('patch_tool', os.path.dirname(os.path.dirname(_h)) + r'\wheel\apply.py')
_t = importlib.util.module_from_spec(_s)
_s.loader.exec_module(_t)
C = _t.A + 'IOS6LeoCell.h'
EDITS = [
    (C, ' return quiet<300ULL*MS?2U:quiet<5000ULL*MS?10U:40U;\n',
     ' static int rest=-1;                               /* leo_cell_dark=1 */\n'
     ' if(rest<0){int word=0;(void)PE_parse_boot_argn("leo_cell_dark",&word,sizeof(word));rest=word==1;}\n'
     ' if(rest&&quiet>=30000ULL*MS&&ios6leo_display_is_dark())return 200U;\n'
     ' return quiet<300ULL*MS?2U:quiet<5000ULL*MS?10U:40U;\n'),
]
_t.H, _t.NEW, _t.MARK, _t.EDITS = _h, [], (C, b'leo_cell_dark'), EDITS
build = _t.build
if __name__ == '__main__':
    _t.main()
