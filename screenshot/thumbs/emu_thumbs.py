"""emu_thumbs.py CARD.qcow2 [--write]   card_thumbs.py on an own emulator card file (emulator off); the shared raw card is only read"""
import ctypes
import os
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
C = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(C))
sys.path[:0] = [W + r'\cydia\tools', W + r'\wifi-panel\tools', W + r'\music']
import emu_persist as ep  # noqa: E402
import fatfile  # noqa: E402
disk = os.path.abspath(sys.argv[1])
ep.DISK = disk
fatfile.open = lambda path, mode='rb': ep.Qcow(disk, mode)
import rootfs_patch as rp  # noqa: E402
rp.qemu_running = lambda: False
path = C + r'\card_thumbs.py'
sys.argv = [path, W + r'\qemu\sd\virtual-sd.img'] + sys.argv[2:]
with open(path, encoding='utf-8') as f:
    exec(compile(f.read(), path, 'exec'), {'__file__': path, '__name__': '__main__'})
