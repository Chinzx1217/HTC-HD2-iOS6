"""mk_smem_cell.py OUT.bin   QEMU ONLY: the synthetic shared memory of W\\tools\\mk_qemu_smem.py plus the channels DS (cid 0) and
DATA1 (cid 7), which the emulator's AT modem needs. The cids are those of the public Linux SMD list, not read from this phone."""
import os
import sys
sys.dont_write_bytecode = True
sys.path.insert(0, os.path.join(os.path.dirname(os.path.abspath(__file__)), '..', '..', 'tools'))
import mk_qemu_smem as m
m.CHANNELS = ((0, b'DS', 0),) + m.CHANNELS + ((7, b'DATA1', 0),)
m.main()
