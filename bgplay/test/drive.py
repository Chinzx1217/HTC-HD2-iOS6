"""drive.py NAME STEP...   the steps of switches\\test\\emu.py (hh, tX,Y lX,Y fX,Y,X2,Y2 kKEY wS s c:SERIAL) on slot SLOT (5); pictures in bgplay\\out\\pics"""
import os
import sys

sys.dont_write_bytecode = True
S = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(S)
os.environ['SW_SLOT'] = os.environ.get('SLOT', '5')
tool = W + r'\switches\test\emu.py'
text = open(tool, encoding='utf-8').read().rstrip()
assert text.endswith('\nmain()')
h = {'__file__': tool, '__name__': 'x'}
exec(compile(text[:-6], tool, 'exec'), h)
h['OUT'] = S + r'\out'
h['steps'](sys.argv[1], sys.argv[2:])
