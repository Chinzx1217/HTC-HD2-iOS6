"""apply.py [write | undo]   (no word = look only)   faster start, part 1: backboardd starts once, not twice.
Seen on the phone in every log of 25 and 26 December: backboardd starts with Apple's renderer, 10 to 30 s later the daemon reads "GPU on" and
the kernel ends it (and usually SpringBoard) to start it again with the GPU. Now the FIRST backboardd of a start waits, before its first
instruction, for the daemon's decision (LEO_HD2_NOTE), 25 s at most; then it goes on, or is ended at once while nothing is loaded yet.
Without the GPU driver or without an answer: as before. leo_board_wait=0 switches it off. Nothing is left out."""
import os
import sys
F = os.path.dirname(os.path.dirname(os.path.abspath(__file__))) + r'\xnu-hd2\xnu\bsd\kern\kern_exec.c'
OLD = '''	if (strncmp(p->p_comm, "SpringBoard", sizeof("SpringBoard")))
		return;
	OSIncrementAtomic((volatile SInt32 *)&leo_save_starts);
'''
NEW = '''	if (!strncmp(p->p_comm, "backboardd", sizeof("backboardd")) && parent->p_pid != 1) {
		static volatile UInt32 once;
		struct leo_hd2_state s;
		int on = 1;

		(void)PE_parse_boot_argn("leo_board_wait", &on, sizeof(on));
		if (on != 1 || !OSCompareAndSwap(0, 1, &once))
			return;
		for (i = 0; i < 250; i++) {	/* the daemon says whether the GPU draws; asked here the start is not lost */
			ios6leo_hd2_state(&s);
			if (s.note || !(s.have & (1U << LEO_HD2_GPU)))
				break;
			(void)tsleep((void *)(uintptr_t)&once, PWAIT, "leoboard", hz / 10);
		}
		printf("leo-board: first backboardd waited %d00 ms for the daemon, answer %u\\n", i, s.note);
		return;
	}
''' + OLD
raw = open(F, 'rb').read()
t = raw.decode('latin1').replace('\r\n', '\n')
word = sys.argv[1] if sys.argv[1:] else ''
if word not in ('', 'write', 'undo'):
    sys.exit(__doc__)
a, b = (NEW, OLD) if word == 'undo' else (OLD, NEW)
if t.count(a) != 1 or (word != 'undo' and NEW in t):
    sys.exit('NOTHING WRITTEN: the place is not as expected')
print('1 place found')
if word:
    t = t.replace(a, b)
    open(F, 'wb').write((t.replace('\n', '\r\n') if b'\r\n' in raw else t).encode('latin1'))
    print('WRITTEN' if word == 'write' else 'UNDONE')