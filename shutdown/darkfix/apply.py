"""apply.py check|write [my-lock]|undo [my-lock]   leo_dark_panel: wake words that are refused are repeated every second until the glass takes them
(review of 29 Dec). After dark\apply.py; undo this one first. For the build after B28."""
import os
import sys
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(H)) + r'\wheel')
import apply as a  # noqa: E402
a.H, a.NEW = H, []
P = a.A + 'IOS6LeoDarkPanel.h'
a.MARK = (P, b'until the glass takes them')
a.EDITS = [
    (P, '   for(unsigned t=0;t<3U&&!ok;t++)ok=dark_wake();\n',
     '   for(unsigned t=0;!ok&&!ios6leo_halting;t++){                          /* until the glass takes them; after a refusal it is not put to sleep again */\n'
     '    ok=dark_wake();if(ok)break;\n'
     '    if(++darkBad<=20U)IOLog("IOS6LEO DARK-PANEL: wake words refused, try %u\\n",t+1U);\n'
     '    if(t>=2U)IOSleep(1000);\n   }\n'
     '   if(!ok)break;                                                        /* the phone switches off: one more try below */\n'),
]
if __name__ == '__main__':
    a.main()