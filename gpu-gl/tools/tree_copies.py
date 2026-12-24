#!/usr/bin/env python3
"""The copies of the hd2gl files inside the kernel tree, after work/gpu-rect/apply.py (and apply_gl.py) has made them once.

  py -3 tree_copies.py                  what differs; nothing is written
  py -3 tree_copies.py write            replace them; refuses while out/BUILD.lock is there
  py -3 tree_copies.py write my-lock    the same for the owner of BUILD.lock

Only whole copies of files from work/gpu-gl are replaced, nothing else in the tree. A copy that somebody changed by hand (neither
a version listed here nor the present one) stops everything.
"""
import hashlib
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
A = os.path.join(W, 'xnu-hd2', 'xnu', 'iokit', 'Drivers', 'KernelBuiltIn', 'ARM', 'AppleARMPlatform')
G = os.path.join(W, 'gpu-gl')
FILES = [('hd2gl_check.inc', 'kernel/hd2gl_check.c'), ('hd2gl_program.inc', 'kernel/hd2gl_program.c'), ('hd2gl_pm4.inc', 'kernel/hd2gl_pm4.c'),
         ('hd2gl_abi.h', 'include/hd2gl_abi.h'), ('hd2gl_check.h', 'kernel/hd2gl_check.h'), ('hd2gl_pm4.h', 'kernel/hd2gl_pm4.h'),
         ('hd2gl_driver.h', 'kernel/hd2gl_driver.h'), ('IOS6LeoGLDriver.cpp', 'kernel/IOS6LeoGLDriver.cpp')]
OPTIONAL = ('hd2gl_driver.h', 'IOS6LeoGLDriver.cpp')            # there only after apply_gl.py
KNOWN = {'c3f5a2403ec613cc', 'eeac62c5ea5aa4a5', '1776751eb3c12236', 'ddd4d49c8abf143b',
         'a52fc7d205ae4a34', '672ed5a37b937f77', 'd826d3bac3f61180', '737af2969bb0cd7d'}        # format 1, 24 Dec 2026


def read(p):
    return open(p, encoding='utf-8', newline='').read()


def digest(t):
    return hashlib.sha256(t.encode()).hexdigest()[:16]


def main():
    todo = []
    for name, source in FILES:
        at = os.path.join(A, name)
        if not os.path.exists(at):
            if name in OPTIONAL:
                print('%-22s not in the tree' % name)
                continue
            sys.exit('%s is not in the tree: run work/gpu-rect/apply.py write first' % name)
        new = read(os.path.join(G, *source.split('/')))
        if name in ('hd2gl_check.h', 'hd2gl_pm4.h'):
            new = new.replace('../include/', '')
        old = read(at)
        if old == new:
            print('%-22s the same' % name)
        elif digest(old) not in KNOWN:
            sys.exit('%s: %s is no version from gpu-gl; nothing written' % (name, digest(old)))
        else:
            print('%-22s %s -> %s' % (name, digest(old), digest(new)))
            todo.append((at, new))
    if sys.argv[1:2] != ['write']:
        return
    if os.path.exists(os.path.join(W, 'out', 'BUILD.lock')) and sys.argv[2:] != ['my-lock']:
        sys.exit('BUILD.lock is there: nothing written')
    for at, new in todo:
        open(at, 'w', encoding='utf-8', newline='').write(new)
    print('%d files written' % len(todo))


if __name__ == '__main__':
    main()
