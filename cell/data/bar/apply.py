"""apply.py SRC-DIR [write | undo]   cell\\auto\\v2\\bar\\apply.py with the leo_cellbar.h of this folder."""
import importlib.util
import os
import sys
sys.dont_write_bytecode = True
HERE = os.path.dirname(os.path.abspath(__file__))
spec = importlib.util.spec_from_file_location('bar_v2', os.path.join(HERE, '..', '..', 'auto', 'v2', 'bar', 'apply.py'))
bar = importlib.util.module_from_spec(spec)
spec.loader.exec_module(bar)
bar.old.NEW['leo_cellbar.h'] = HERE + r'\leo_cellbar.h'
bar.old.NEW['leo_cell_abi.h'] = HERE + r'\leo_cell_abi.h'   # the header of the kernel tree: same size, verdict where spare[0] was
if __name__ == '__main__':
    bar.old.main()
