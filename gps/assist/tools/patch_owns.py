"""patch_owns.py [go | undo]   one line in bsd\\kern\\kern_exec.c, leo_back_owns(): locationd keeps the variable that leo_wifiloc gives it. Without a word: check only.
Why: launchd starts locationd with the mark "has changed users"; dyld asks issetugid() and then throws DYLD_INSERT_LIBRARIES away without a word. The other
programs we give a library are on the list in leo_back_owns(), locationd was forgotten: leo-wifiloc.dylib was never loaded, on any kernel so far (seen in the
emulator, B14u: leo_wifiloc_pid = 20, crashes 0, library not in locationd's list of images). Only the process the kernel itself has just given the library."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
PATH = W + r'\xnu-hd2\xnu\bsd\kern\kern_exec.c'
OLD = b'\t    (leo_weather_pid && pid == leo_weather_pid))\n\t\treturn 1;\n'
NEW = b'\t    (leo_weather_pid && pid == leo_weather_pid) || (leo_wifiloc_pid && pid == leo_wifiloc_pid))\n\t\treturn 1;\n'
mode = sys.argv[1] if len(sys.argv) > 1 else ''
if mode not in ('', 'go', 'undo') or len(sys.argv) > 2:
    sys.exit(__doc__)
s = open(PATH, 'rb').read()
a, b = (NEW, OLD) if mode == 'undo' else (OLD, NEW)
if s.count(b) == 1 and not s.count(a):
    sys.exit(print('already done'))
if s.count(a) != 1 or s.count(b) or s.find(b'static pid_t leo_wifiloc_pid;') > s.find(a):
    sys.exit('STOP: the place is not there exactly once; nothing written')
if mode:
    open(PATH, 'wb').write(s.replace(a, b))
print('written' if mode else 'fits; nothing written')
