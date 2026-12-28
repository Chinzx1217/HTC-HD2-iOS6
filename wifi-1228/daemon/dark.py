"""dark.py daemon|xtra SRC check|write|undo      for "sim": no loop every second while the screen is dark, see leo_dark.h.
daemon  SRC = the folder daemon-src that is built. leo_dark.h is new there; daemon.c, save.c, helpers.c, clock.c, wifi_auto.c change.
        Fits before or after quiet.py bar and helpers. (quiet.py save, only a proposal, fits too.)
xtra    SRC = gps\\xtra\\src; leo_dark.h is new there, main.c changes. gps\\xtra\\make.py copies only xtra.c, xtra.h, main.c: add 'leo_dark.h' to that line.
Libraries: notify_register_file_descriptor, select, pipe, fcntl, read, write, all in libSystem."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.dont_write_bytecode = True
sys.path.insert(0, HERE)
from quiet import change  # noqa: E402

NEW = 'leo_dark.h'
EDITS = {'daemon': {
    'daemon.c': [
        ('#include "runtime_abi.h"\n', '#include "runtime_abi.h"\n#include "leo_dark.h"\nleo_u32 leo_slept=1; /* seconds since the last round; for those who count rounds */\n'),
        ('static void stop_signal(int sig){(void)sig;stopping=1;}\n', 'static void stop_signal(int sig){(void)sig;stopping=1;leo_dark_poke();}\nstatic void child_signal(int sig){(void)sig;leo_dark_poke();} /* a helper ended: look at once */\n'),
        (' (void)signal(15,stop_signal);(void)signal(2,stop_signal);\n', ' leo_dark_begin();\n (void)signal(15,stop_signal);(void)signal(2,stop_signal);(void)signal(20,child_signal);\n'),
        ('  (void)sleep(1);\n }\n leo_switches_tick(1);\n', '  leo_u64 before=seconds(&tb);\n  if(!stopping)leo_dark_rest(before,child.pid>0,config.eligible!=0,1);\n'
         '  leo_slept=(leo_u32)(seconds(&tb)-before);if(!leo_slept)leo_slept=1;\n }\n leo_switches_tick(1);\n')],
    'save.c': [
        ('/* once a second; last = the system is going down */\nvoid leo_save_tick(int last)\n', '/* once a second, in the dark once a minute; last = the system is going down */\nextern leo_u32 leo_slept;\nvoid leo_save_tick(int last)\n'),
        ('	++ticks;\n	if (rest) --rest;\n', '	ticks += leo_slept;\n	if (leo_slept >= SCAN_TICKS) ticks -= ticks % (leo_slept >= 30 ? 60 : SCAN_TICKS);      /* a long sleep ends with a look */\n'
         '	rest = rest > leo_slept ? rest - leo_slept : 0;\n')],
    'helpers.c': [
        ('void leo_helpers_tick(void)\n', 'extern leo_u32 leo_slept;\nvoid leo_helpers_tick(void)\n'),
        ('	++ticks;\n', '	ticks += leo_slept;\n')],
    'clock.c': [
        ('void leo_clock_tick(int connected)\n', 'extern leo_u32 leo_slept;\nvoid leo_clock_tick(int connected)\n'),
        ('	if (wait) { --wait; return; }\n', '	if (wait) { wait = wait > leo_slept ? wait - leo_slept : 0; return; }\n')],
    'wifi_auto.c': [
        ('	if (now < a->next) return;\n', '	if (in->state == 1 && a->next < now + LEO_AUTO_GRACE) a->next = now + LEO_AUTO_GRACE;   /* the radio is only just being switched on */\n	if (now < a->next) return;\n')]},
    'xtra': {'main.c': [
        ('#include "xtra.h"\n', '#include "xtra.h"\n#include "leo_dark.h"\n'),
        ('	for (;;) {\n		int did', '	leo_dark_begin();\n	for (;;) {\n		int did'),
        ('		(void)sleep(5);\n', '		struct leo_xtra_state s;\n		leo_dark_rest(uptime(), !state(&s) && s.wanted, 0, 5);          /* GPS in use in the dark: as before */\n')]}}

if __name__ == '__main__':
    if len(sys.argv) != 4 or sys.argv[1] not in EDITS or sys.argv[3] not in ('check', 'write', 'undo'):
        sys.exit(__doc__)
    src, undo, made = sys.argv[2], sys.argv[3] == 'undo', {}
    for name, edits in EDITS[sys.argv[1]].items():
        with open(os.path.join(src, name), 'rb') as f:
            b = f.read()
        made[name] = change(b, edits, undo)
        if change(made[name], edits, not undo) != b:
            sys.exit('NOTHING WRITTEN: the way back does not give the same bytes')
    there, own = os.path.join(src, NEW), open(os.path.join(HERE, NEW), 'rb').read()
    if os.path.exists(there) != undo or (undo and open(there, 'rb').read() != own):
        sys.exit('NOTHING WRITTEN: leo_dark.h is %s there' % ('not as mine' if undo else 'already'))
    if sys.argv[3] != 'check':
        for name, b in made.items():
            with open(os.path.join(src, name), 'wb') as f:
                f.write(b)
        if undo:
            os.remove(there)
        else:
            with open(there, 'wb') as f:
                f.write(own)
    print(sys.argv[1], ', '.join(made), 'checked' if sys.argv[3] == 'check' else sys.argv[3])
