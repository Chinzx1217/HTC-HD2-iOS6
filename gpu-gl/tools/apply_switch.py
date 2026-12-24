#!/usr/bin/env python3
"""Puts the "gpu ios" switch (kernel/IOS6LeoGLSwitch.cpp) into the kernel tree: the file itself, one question in kern_exec.c, one
line in kern_exit.c, one line in files.arm. The functions it calls and that call it are in the GPU driver and the serial command.

  py -3 apply_switch.py                  check only
  py -3 apply_switch.py write            do it; refuses while out/BUILD.lock is there
  py -3 apply_switch.py write my-lock    the same for the owner of BUILD.lock

Can be run again: then only the file is replaced. Everything is checked before anything is written.
"""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
X = os.path.join(W, 'xnu-hd2', 'xnu')
A = 'iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/'
new = {}


def load(name):
    return open(os.path.join(X, *name.split('/')), encoding='utf-8', newline='').read()


def put(name, old, text, sign):
    t = load(name)
    nl = '\r\n' if '\r\n' in t else '\n'
    t = t.replace('\r\n', '\n')
    if sign in t:
        assert t.count(text) == 1, name + ' has another version of this change'
        print('%-22s there already' % name.rsplit('/', 1)[1])
        return
    assert t.count(old) == 1, (name, t.count(old), old[:60])
    new[name] = t.replace(old, text).replace('\n', nl)
    print('%-22s will be changed' % name.rsplit('/', 1)[1])


OLD = '\tleo_back_forget(vfs_context_proc(imgp->ip_vfs_context)->p_pid);\n'
put('bsd/kern/kern_exec.c', OLD, OLD + '''\t{	/* "gpu ios on": backboardd draws through our GL engine (IOS6LeoGLSwitch.cpp); nothing happens while it is off */
		extern void ios6leo_gl_exec(int pid, const char *path, char *env, const char *end);
		extern const char *ios6leo_gl_env(int pid, unsigned n);
		int leo_gl_pid = vfs_context_proc(imgp->ip_vfs_context)->p_pid;
		unsigned leo_gl_n;
		const char *leo_gl_more;

		ios6leo_gl_exec(leo_gl_pid, imgp->ip_strings, imgp->ip_endargv, imgp->ip_strendp);
		for (leo_gl_n = 0; (leo_gl_more = ios6leo_gl_env(leo_gl_pid, leo_gl_n)) != NULL; leo_gl_n++) {
			if (imgp->ip_argspace < 1024 || imgp->ip_strspace < 1024)
				break;
			error = exec_add_user_string(imgp, CAST_USER_ADDR_T(leo_gl_more), UIO_SYSSPACE, TRUE);
			if (error)
				goto bad;
			imgp->ip_argspace -= new_ptr_size;
			imgp->ip_envc++;
		}
	}
''', 'ios6leo_gl_exec(')
OLD = '\t\tleo_back_exit(pid, exitval);\n'
put('bsd/kern/kern_exit.c', OLD, OLD + '''\t}
	{
		extern void ios6leo_gl_exit(int pid, int status);
		ios6leo_gl_exit(pid, exitval);
''', 'ios6leo_gl_exit(')
OLD = A + 'IOS6LeoGPU.cpp optional iokitcpp\n'
put('iokit/conf/files.arm', OLD, OLD + A + 'IOS6LeoGLSwitch.cpp optional iokitcpp\n', 'IOS6LeoGLSwitch.cpp')
FILE = A + 'IOS6LeoGLSwitch.cpp'
own = open(os.path.join(W, 'gpu-gl', 'kernel', 'IOS6LeoGLSwitch.cpp'), encoding='utf-8', newline='').read()
if not os.path.exists(os.path.join(X, *FILE.split('/'))) or load(FILE) != own:
    new[FILE] = own
    print('%-22s will be written' % 'IOS6LeoGLSwitch.cpp')

if sys.argv[1:2] == ['write']:
    if os.path.exists(os.path.join(W, 'out', 'BUILD.lock')) and sys.argv[2:] != ['my-lock']:
        sys.exit('BUILD.lock is there: nothing written')
    for name, text in new.items():
        open(os.path.join(X, *name.split('/')), 'w', encoding='utf-8', newline='').write(text)
    print('%d files written' % len(new))
