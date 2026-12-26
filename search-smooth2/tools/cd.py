"""cd.py ADDR LEN ...   disassembles shared-cache code (unslid addresses), names for branch targets"""
import sys, os
sys.dont_write_bytecode = True
import names, capstone, bisect
sys.path.insert(0, names.W + r'\tools')
a = [int(x, 16) for x in sys.argv[1:]]
sys.argv = sys.argv[:1]
import cachesym as cs
N = names.Names(0x1000, 0)
md = capstone.Cs(capstone.CS_ARCH_ARM, capstone.CS_MODE_THUMB)
for va, n in zip(a[::2], a[1::2]):
    print('==', hex(va), N(va))
    for i in md.disasm(cs.fork.read(cs.at(va), n), va):
        note = ''
        if i.mnemonic[:1] == 'b' and '#0x' in i.op_str:
            t = int(i.op_str.split('#')[1], 16)
            note = N(t) if not va <= t < va + n else ''
        print(' %x %-8s %-30s %s' % (i.address, i.mnemonic, i.op_str, note))
