"""Apply and undo of kernel\\apply_check.py in memory: the undo has to give back every byte. Reads the tree, writes nothing."""
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'kernel'))
import apply_check as p

before = {path: p.read(path) for path, _, _ in p.EDITS}
real = p.read
after = p.build(False)
p.read = lambda path: after[path] if path in after else real(path)
back = p.build(True)
bad = 0
for path, old in before.items():
    new = after[path]
    ok = back[path] == old and new != old
    crlf, lf = old.count(b'\r\n'), old.count(b'\n') - old.count(b'\r\n')
    same = new.count(b'\r\n') == crlf if lf > crlf else new.count(b'\n') - new.count(b'\r\n') == lf    # the new lines end as most lines do
    bad += not (ok and same)
    print('OK ' if ok and same else 'BAD', os.path.basename(path), len(old), '->', len(new), 'undo exact:', back[path] == old, 'line ends:', same)
sys.exit('FAILED' if bad else None)
