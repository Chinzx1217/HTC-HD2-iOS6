"""Choose how much RAM the booter in an HD2 zImage gives to iOS.

The size is not decided by the kernel or by ATAG_MEM: the booter
(genericbooter, leo_boot_init) loads two constants, physBase and memSize.
The kernel takes whatever it is handed, so this edits the finished zImage.

  kmem.py IN              show
  kmem.py IN OUT big      0x12000000 + 452 MB (needs a zImage that ends below 0x12000000)
  kmem.py IN OUT small    0x20000000 + 231 MB (the original)

Why this window: tytung's Leo Linux kernel gives Android one bank,
0x11800000 + 0x1E7C0000 (board-htcleo.h MSM_EBI1_BANK0), so everything from
0x11800000 belongs to the applications processor; the QDSP6 is below it. The
booter itself runs at 0x11808000. The top stays under the original author's
0x2E700000 limit.
"""
import struct
import sys

LOAD = 0x11808000
#          physBase    memSize     mov r1      mov r2      mov r3,#MB  movt r2,#end>>16
PLANS = {
    'small': (0x20000000, 0x0E700000, 0xE3A01202, 0xE3A026E7, 0xE3A030E7, 0xE3422E70),
    'big': (0x12000000, 0x1C400000, 0xE3A01412, 0xE3A02571, 0xE3A03F71, 0xE3422E40),
}
SPOTS = (0x1B1C, 0x1B20, 0x1B38, 0x1B40)     # file offsets of the four instructions


def ror8(word):
    rot, imm = (word >> 8 & 15) * 2, word & 255
    return (imm >> rot | imm << (32 - rot)) & 0xFFFFFFFF if rot else imm


for base, size, a, b, c, d in PLANS.values():     # the encodings really say what the table says
    end = (d >> 4 & 0xF000 | d & 0xFFF) << 16
    assert (ror8(a), ror8(b), ror8(c), end) == (base, size, size >> 20, base + size)

z = bytearray(open(sys.argv[1], 'rb').read())
now = tuple(struct.unpack_from('<I', z, o)[0] for o in SPOTS)
name = [n for n, p in PLANS.items() if p[2:] == now]
if not name:
    sys.exit('this booter is not known: ' + ' '.join('%08x' % w for w in now))
print('%s: %s, 0x%08x + %d MB' % (sys.argv[1], name[0], PLANS[name[0]][0], PLANS[name[0]][1] >> 20))
if len(sys.argv) > 3:
    plan = PLANS[sys.argv[3]]
    if LOAD + len(z) > plan[0]:
        sys.exit('zImage is too big: it would be overwritten while it loads the kernel')
    for o, w in zip(SPOTS, plan[2:]):
        struct.pack_into('<I', z, o, w)
    open(sys.argv[2], 'wb').write(z)
    print('%s: %s, 0x%08x + %d MB' % (sys.argv[2], sys.argv[3], plan[0], plan[1] >> 20))
