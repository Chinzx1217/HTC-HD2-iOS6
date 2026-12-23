"""Run hd2.py commands against one of several emulators at the same time.

  emu_multi.py N <hd2.py arguments>     N = 1..3

Each N has its own run folder (qemu/run-N), QMP port (4450+N) and USB serial
port (5560+N); the SD image is shared through QEMU's -snapshot, never written.
Needs HD2_ARCHIVE like hd2.py.
"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, 'X:/qemu')
import hd2

n = int(sys.argv[1])
assert 1 <= n <= 3
hd2.RUNDIR = 'X:/qemu/run-%d' % n
os.makedirs(hd2.RUNDIR, exist_ok=True)
args = sys.argv[2:]
qmp = ['--port', str(4450 + n)]
if args[0] == 'run':
    args = ['run', '--snapshot', '--keep-log', '--usb-serial', str(5560 + n), '--usb-dtr', '--priority', 'normal'] + args[1:]
sys.argv = ['hd2.py'] + qmp + args
hd2.main()
