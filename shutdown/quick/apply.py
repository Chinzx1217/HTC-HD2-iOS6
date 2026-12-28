"""apply.py [check | write [my-lock] | undo [my-lock]]   leo_boot_quick=1 and times in the start log. For B27.
leo_boot_quick=1: the storage writer does not start a save by its timers until 45 s after SpringBoard started, 180 s after the storage opened at most.
 So the card belongs to the programs that are being loaded. Nothing is left out: every change waits in RAM as always and is saved right after.
 The save comes at once, as before, when RAM is half full, somebody waits for room, the screen goes dark, or the phone switches off.
 Battery pulled meanwhile: the card still has the last complete save, only what this start itself changed is made again. Start guard, page checks,
 journal play-back: untouched. Without the word: exactly the timers of today.
Always: PROC spawn / exec lines end with t=<ms since the kernel began>, so the next phone log shows where the start spends its time."""
import importlib.util
import os
import sys

sys.dont_write_bytecode = True
_h = os.path.dirname(os.path.abspath(__file__))
_s = importlib.util.spec_from_file_location('patch_tool', os.path.dirname(os.path.dirname(_h)) + r'\wheel\apply.py')
_t = importlib.util.module_from_spec(_s)
_s.loader.exec_module(_t)
P, E = _t.A + 'IOS6LeoPersist.h', r'bsd\kern\kern_exec.c'
EDITS = [
    (P, 'void IOS7LeoHFSFile::persistLoop()\n{\n LeoPersistState *s=persist;leo_persist *p=&s->p;bool told=false;\n',
        'enum { PERSIST_QUICK_MOST=180, PERSIST_QUICK_AFTER=45 }; /* s after the storage opened / after SpringBoard started */\n'
        'void IOS7LeoHFSFile::persistLoop()\n{\n LeoPersistState *s=persist;leo_persist *p=&s->p;bool told=false;\n'
        ' int quick=0;(void)PE_parse_boot_argn("leo_boot_quick",&quick,sizeof(quick));\n'),
    (P, '  if(!p->sealing&&dirty&&(s->flush||persistSoon||now-s->lastWrite>=5U*PERSIST_SECOND||now-s->firstDirty>=30U*PERSIST_SECOND)){\n',
        '  /* leo_boot_quick=1: while the phone starts the card is for reading; step() below still makes room when RAM fills */\n'
        '  const uint32_t up=ios6leo_springboard_starts();\n'
        '  const bool hold=quick==1&&now-s->started<PERSIST_QUICK_MOST*PERSIST_SECOND&&(!up||up!=s->starts||now-s->startsSince<PERSIST_QUICK_AFTER*PERSIST_SECOND);\n'
        '  if(!hold&&quick==1){quick=2;IOLockUnlock(mutex);IOLog("leo-quick: saving begins %u ms after the storage opened\\n",(unsigned)((now-s->started)/1000000ULL));IOLockLock(mutex);continue;}\n'
        '  if(!p->sealing&&dirty&&(s->flush||persistSoon||(!hold&&(now-s->lastWrite>=5U*PERSIST_SECOND||now-s->firstDirty>=30U*PERSIST_SECOND)))){\n'),
    (E, '#define LEO_BACK_FILE "/usr/lib/leo-back.dylib"\n', '#define LEO_BACK_FILE "/usr/lib/leo-back.dylib"\nextern uint64_t mach_absolute_time(void);	/* ns in this kernel */\n'),
    (E, '		printf("PROC spawn pid=%d parent=%d(%s) comm=%s error=%d\\n",\n		       p->p_pid, ap->p_pid, ap->p_comm, p->p_comm, error);\n',
        '		printf("PROC spawn pid=%d parent=%d(%s) comm=%s error=%d t=%u\\n",\n		       p->p_pid, ap->p_pid, ap->p_comm, p->p_comm, error, (unsigned)(mach_absolute_time() / 1000000ULL));\n'),
    (E, '		printf("PROC exec pid=%d comm=%s error=%d\\n", p->p_pid, p->p_comm, error);\n',
        '		printf("PROC exec pid=%d comm=%s error=%d t=%u\\n", p->p_pid, p->p_comm, error, (unsigned)(mach_absolute_time() / 1000000ULL));\n'),
]
_t.H, _t.NEW, _t.MARK, _t.EDITS = _h, [], (P, b'leo_boot_quick'), EDITS
build = _t.build
if __name__ == '__main__':
    _t.main()