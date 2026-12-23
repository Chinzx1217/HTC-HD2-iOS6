"""card_update.py TARGET [--write] [--no-back]   TARGET = the mounted card like G:, or the emulator's card image.
Everything the card needs for tonight's version, on top of the installed sound layers, player and song:
  1. card_hal.py    the new sound plug-in (must be in before the new kernel runs)
  2. card_back.py   /usr/lib/leo-back.dylib for the back key (does nothing without leo_back_key=1)
All parts are checked first; only if every check passes and --write is given are they written.
Parts that are there already are skipped. HD2_UNDO=FILE keeps the old bytes (tools\\undo.py puts them back).
The kernel (XNUNEW\\zImage) is not touched."""
import os
import subprocess
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PARTS = [('sound plug-in', W + r'\tools\card_hal.py', ('CHECK OK', 'already there'), ('WRITTEN', 'already there')),
         ('back key library', W + r'\back-key\tools\card_back.py', ('PLAN OK',), ('PLAN OK',))]
if '--no-back' in sys.argv:
    PARTS.pop()
target, write = sys.argv[1], '--write' in sys.argv


def run(name, tool, good, *more):
    p = subprocess.run([sys.executable, tool, target, *more], capture_output=True, text=True)
    out = (p.stdout + p.stderr).strip()
    print('--- %s\n%s' % (name, out), flush=True)
    if not any(g in out for g in good) or 'DIFFERS' in out or 'Traceback' in out:
        sys.exit('STOP: %s failed' % name)


for name, tool, check, _done in PARTS:
    run(name, tool, check)
if not write:
    sys.exit(print('ALL CHECKS OK, nothing written'))
for name, tool, _check, done in PARTS:
    run(name, tool, done, '--write')
for name, tool, _check, _done in PARTS:
    run(name + ' (again, must be there)', tool, ('already',))
print('ALL WRITTEN')
