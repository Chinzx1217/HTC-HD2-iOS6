r"""apply.py [write [my-lock] | undo [my-lock]] [--tree DIR]
The kernel also takes a fifth exact leo-search.dylib: home1228\out (status bar, dock, pages, icon shape, Home). The four it takes now stay good, so
kernel and card can change apart. Needs the fourth (winkey\screen\apply.py) in the tree. No boot words. It is folderkeys\apply.py itself with other
numbers: same checks, same undo. After every new build of the library: undo with the old out\ first, then build, then write again."""
import os
import sys

S = os.path.dirname(os.path.abspath(__file__))
F = os.path.dirname(S) + r'\folderkeys\apply.py'
with open(F, encoding='utf-8') as f:
    t = f.read()
for a, b, n in ((r"ME + r'\made", r"ME + r'\out", 2), ('made\\\\ does', 'out\\\\ does', 1), ('W = os.path.dirname(ME)', 'W = os.path.dirname(ME)', 1),
                ('/* or this one: folderkeys, the back key closes the keyboard of a folder name too */', '/* or this one: home1228, the same with the extras of the home screen and the status bar */', 1),
                ('LEO_SEARCH4_BYTES', 'LEO_SEARCH5_BYTES', 2), ('leo_search4_sha256', 'leo_search5_sha256', 2), ('leo_search4_cdhash', 'leo_search5_cdhash', 2),
                ('LEO_SEARCH3_BYTES', 'LEO_SEARCH4_BYTES', 1), ('leo_search3_sha256', 'leo_search4_sha256', 1), ('leo_search3_cdhash', 'leo_search4_cdhash', 1)):
    if t.count(a) != n:
        sys.exit('NOTHING WRITTEN: folderkeys\\apply.py is not the known one: %s %d' % (a, t.count(a)))
    t = t.replace(a, b)
exec(compile(t, F, 'exec'), {'__name__': '__main__', '__file__': os.path.abspath(__file__), '__doc__': __doc__})
