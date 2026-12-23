#!/usr/bin/env python3
"""Make a SYNTHETIC shared-memory (SMEM) image for the QEMU htcleo model.

QEMU ONLY.  This is not a dump of a phone.  On a real HD2 the modem boot
loaders and AMSS create the SMEM heap; the emulator's modelled baseband
(baseband=hle) takes it from a file (-global msm-modem.smem-image=FILE, or
smem.bin in the run directory) and starts with an empty SMEM when there is
none - then there is no SMSM state and no SMD channel, and the audio driver
(IOS6LeoAudio.cpp) correctly stops with "channel not found".

The image holds only what the audio beep needs, at the rows / ids / sizes the
pinned real dump has (research/ios6-run45-audio-20261019/hardware/
HARDWARE-PATH.md, tools/leo-audio-tests/test_smem.py):
  item 13   SMD channel allocation table, 64 x 32 bytes, at 0xd1c8
  item 85   SMSM shared state, 32 bytes
  row  2    RPCCALL     edge 0 (modem)   kind unknown -> stream (cid rule)
  row 43    DAL_AQ_AUD  edge 1 (QDSP6)
  row 46    DAL00       edge 1 (QDSP6)   (the one the driver must NOT pick)
  row 48    DAL00       edge 0 (modem)
each with a 40-byte v2 state item (14 + cid) and a 16 KiB FIFO (338 + cid).

usage: mk_qemu_smem.py OUT.bin
"""
import struct
import sys

SIZE = 1 << 20
TABLE_OFF = 0xD1C8
CHANNELS = ((2, b'RPCCALL', 0), (43, b'DAL_AQ_AUD', 1),
            (46, b'DAL00', 1), (48, b'DAL00', 0))


def main():
    d = bytearray(SIZE)
    state = {'free': TABLE_OFF}

    def alloc(item, size):
        off = state['free']
        struct.pack_into('<4I', d, 0xD0 + item * 16, 1, off, size, 0)
        state['free'] = off + ((size + 7) & ~7)
        return off

    struct.pack_into('<I', d, 0x40 + 4 * 4, 724996)        # version[4]
    table = alloc(13, 64 * 32)
    alloc(7, 32)                                           # spinlock array
    alloc(85, 32)                                          # SMSM state
    for cid, name, edge in CHANNELS:
        e = table + cid * 32
        d[e:e + len(name)] = name
        struct.pack_into('<3I', d, e + 20, cid, edge, 1)   # cid, ctype, ref
        alloc(14 + cid, 40)
        alloc(338 + cid, 16384)
    struct.pack_into('<4I', d, 0xC0, 1, state['free'], SIZE - state['free'], 0)
    open(sys.argv[1], 'wb').write(d)
    print('%s: synthetic QEMU SMEM, heap used up to 0x%x' % (sys.argv[1],
                                                           state['free']))


if __name__ == '__main__':
    main()
