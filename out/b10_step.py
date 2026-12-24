"""b10_step.py SCRIPT ARGS...   runs one card step so that its undo journal also keeps what was in free blocks: a later step may use the
blocks an earlier one has just freed, and going back over both needs their old content. Used by b10_install.py."""
import os
import runpy
import sys

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
sys.path[:0] = [W + r'\music', W + r'\wifi-panel\tools']
import hfs_add  # noqa: E402


def commit(self, f):
    for part in (self.fresh, self.writes):
        for at, new in part:
            f.seek(at)
            f.write(new)
        f.flush()
        if hasattr(f, 'fileno'):
            os.fsync(f.fileno())


assert 'free blocks before is not worth' in hfs_add.Changes.commit.__doc__
hfs_add.Changes.commit = commit
sys.argv = sys.argv[1:]
sys.path[0:0] = [os.path.dirname(sys.argv[0])]
runpy.run_path(sys.argv[0], run_name='__main__')
