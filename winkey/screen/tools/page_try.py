r"""page_try.py [MODULE ...]   test only: cydia\switch\make.py build with screen_edits.py, everything into winkey\screen\made and out\panel. The one bundle for the card is made by its owner."""
import os, sys
S = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
C = os.path.dirname(os.path.dirname(S)) + r'\cydia\switch'
O = S
os.makedirs(O + r'\out', exist_ok=True)
t = open(C + r'\make.py', encoding='utf-8').read()
for a, b in (("S + r'\\out', S + r'\\made\\panel'", "%r, %r" % (O + r'\out', O + r'\made\panel')), ("% (S, H)", "%% (%r, H)" % O), ("open(S + r'\\TESTED.json', 'w')", "open(%r, 'w')" % (O + r'\TESTED.json'))):
    assert t.count(a) == 1, a
    t = t.replace(a, b)
sys.argv = ['make.py', 'build', C + r'\apn_edits.py', S + r'\screen_edits.py'] + sys.argv[1:]
exec(compile(t, C + r'\make.py', 'exec'), {'__name__': '__main__', '__file__': C + r'\make.py'})
