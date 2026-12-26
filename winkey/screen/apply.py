r"""apply.py [write [my-lock] | undo [my-lock]] [--tree DIR]   INSTEAD OF folderkeys\apply.py, never both.
The kernel also takes winkey\screen\out\leo-search.dylib as the fourth exact leo-search.dylib: folderkeys + the screen choices of the Windows key + the
flashlight step. No kernel code changes. It is folderkeys\apply.py itself with that file: same checks, same undo. If that patch is in the tree: undo it first."""
import os, sys
S = os.path.dirname(os.path.abspath(__file__))
F = os.path.dirname(os.path.dirname(S)) + r'\folderkeys\apply.py'
t = open(F, encoding='utf-8').read()
assert t.count("ME + r'\\made\\") == 2, 'folderkeys\\apply.py is not the known one'
t = t.replace("ME + r'\\made\\", repr(S)[:-1] .replace("'", "r'", 1).replace('\\\\', '\\') + "\\out\\")
place = os.path.dirname(os.path.dirname(S)) + r'\xnu-hd2\xnu\security\leo_search_identity.h'
if '--tree' in sys.argv:
    place = sys.argv[sys.argv.index('--tree') + 1] + r'\xnu-hd2\xnu\security\leo_search_identity.h'
if 'undo' not in sys.argv and 'LEO_SEARCH4_BYTES' in open(place, encoding='latin1').read():
    sys.exit('NOTHING WRITTEN: there is a fourth library in this tree already')
exec(compile(t, F, 'exec'), {'__name__': '__main__', '__file__': F, '__doc__': __doc__})
