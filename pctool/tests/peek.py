"""peek.py CARD.qcow2 ls PATH [DEPTH] | get PATH FILE     reads an emulator card (storage if there, else ROOTFS.HFS). Only reads."""
import os
import sys

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
sys.path[:0] = [W + r'\cydia\tools', W + r'\bt-rootfs\tools']


def volume(card):
    os.environ['HD2_PERSIST_CARD'] = os.path.relpath(card, W + r'\cydia\out\emu')
    import emu_persist as ep
    ep.DISK = os.path.abspath(card)
    P = ep.pc_side()
    import hfs
    f = P.open_view(ep.DISK) or P.Place(ep.DISK).base()
    return f, hfs.Volume(f)


def tree(v, path, depth):
    for r in v.listdir(path):
        p = v.perms(r)
        print('%s %6o %d:%d %9s %s/%s' % ('d' if r['type'] == 1 else '-', p['mode'], p['uid'], p['gid'], v.data_fork(r).size if r['type'] == 2 else '', path, r['name']))
        if r['type'] == 1 and depth:
            tree(v, path + '/' + r['name'], depth - 1)


if __name__ == '__main__':
    sys.stdout.reconfigure(errors='replace')
    f, v = volume(sys.argv[1])
    print(type(f).__name__, 'free', v.free_blocks * v.bs >> 20, 'MB')
    if sys.argv[2] == 'ls':
        tree(v, sys.argv[3], int(sys.argv[4]) if len(sys.argv) > 4 else 0)
    else:
        with open(sys.argv[4], 'wb') as o:
            o.write(v.read_file(sys.argv[3]))
