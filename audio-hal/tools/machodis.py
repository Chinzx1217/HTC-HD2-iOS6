#!/usr/bin/env python3
"""Disassemble a Mach-O file that lives inside ROOTFS.HFS (research aid).

  machodis.py ROOTFS.HFS /path/in/image OUT.txt [plist]

The file is read in place out of the image into a temporary folder that is
removed again; OUT.txt gets llvm-objdump's symbol table, load commands,
lazy/non-lazy pointer bindings and Thumb-2/ARM disassembly, plus the C
strings.  With "plist" the file is just printed as text.
"""
import os
import subprocess
import sys
import tempfile

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(HERE, '..', '..', 'wifi-panel', 'tools'))
import hfs  # noqa: E402

LLVM = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin'


def main(argv):
    data = hfs.Volume(argv[1]).read_file(argv[2])
    if len(argv) > 4 and argv[4] == 'plist':
        open(argv[3], 'wb').write(data)
        return
    with tempfile.TemporaryDirectory() as td:
        p = os.path.join(td, 'x.bin')
        open(p, 'wb').write(data)
        out = []
        for args in (['--macho', '--private-headers'], ['-t'], ['--macho', '--bind', '--lazy-bind', '--exports-trie'],
                     ['--macho', '--indirect-symbols'], ['--macho', '-d', '--no-show-raw-insn'],
                     ['--macho', '-s', '--section=__TEXT,__cstring'], ['--macho', '-s', '--section=__DATA,__data'],
                     ['--macho', '-s', '--section=__DATA,__const'], ['--macho', '-s', '--section=__TEXT,__const']):
            r = subprocess.run([LLVM + r'\llvm-objdump.exe'] + args + [p], capture_output=True, text=True, errors='replace')
            out.append('#### ' + ' '.join(args) + '\n' + r.stdout + r.stderr)
    open(argv[3], 'w', encoding='utf-8', newline='\n').write('\n'.join(out))
    print(argv[3], len(data), 'bytes read')


if __name__ == '__main__':
    main(sys.argv)
