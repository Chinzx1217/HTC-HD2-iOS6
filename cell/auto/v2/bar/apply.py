"""apply.py SRC-DIR [write | undo]   like cell\\ios\\bar\\apply.py (its places in statusbar.c and helpers.c), with leo_cellbar.h and leo_cellbar_look.h of
this folder: the bar never says "Searching" for ever, and says something also without kern.leocell. Contains the words of cell\\bars\\apply.py."""
import importlib.util
import os
import sys
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
CELL = os.path.dirname(os.path.dirname(os.path.dirname(HERE)))
spec = importlib.util.spec_from_file_location('old_bar', CELL + r'\ios\bar\apply.py')
old = importlib.util.module_from_spec(spec)
spec.loader.exec_module(old)
old.NEW['leo_cellbar.h'] = HERE + r'\leo_cellbar.h'
old.NEW['leo_cellbar_look.h'] = HERE + r'\leo_cellbar_look.h'
A = 'return (cell_look() && cell_bar(data, &cell, cell_says, bars, cell_language())) || bars;'
assert sum(e[2].count(A) for e in old.EDITS) == 1
old.EDITS = [(n, a, b.replace(A, 'return cell_fill(data, bars) || bars;')) for n, a, b in old.EDITS]
if __name__ == '__main__':
    old.main()
