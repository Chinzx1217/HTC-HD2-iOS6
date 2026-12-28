"""b27b.py check|write [my-lock]|undo [my-lock]   small second build after B27: the wheel painted into the shown picture, the guard of the
key timer, key 8 without 32 and 64. Uses wheel/apply.py's machine (exact places, way back proven byte for byte)."""
import os
import sys
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(H)) + r'\wheel')
import apply as a  # noqa: E402
a.H = H
a.NEW = ['leo_wheel_glass.h', 'IOS6LeoKeyGuard.h']
P, K, S, T, M = r'pexpert\arm\pe_qsd8250_leo.c', r'bsd\kern\kern_exec.c', a.A + 'IOS6LeoWheel.h', a.A + 'IOS7LeoHIDTouch.cpp', a.A + 'IOS6LeoSmooth.h'
a.MARK = (P, b'ios6leo_wheel_paint')
PAINT = '''/* The wheel of the power off and the respring, straight into the picture the panel reads now: no command to the display, no lock, about 0.2 ms.
 * Masked: nobody can change the shown picture meanwhile. A new picture gets it with the next call. */
#include "../../iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/leo_wheel_glass.h"
void ios6leo_wheel_paint(unsigned step);
void ios6leo_wheel_paint(unsigned step)
{
 boolean_t e=ml_set_interrupts_enabled(FALSE);
 volatile uint32_t *to=leo_scanout_pixels?(volatile uint32_t *)(uintptr_t)leo_scanout_pixels:leo_pixels;
 if(to&&leo_pixels&&leo_mdp&&leo_bgra_active&&leo_graphics_owner&&!leo_fatal_active){leo_wheel_glass_draw(to,step);leo_sync();}
 ml_set_interrupts_enabled(e);
}
'''
SYSCTL = '''/*
 * kern.leowheel: leo-respring asks for the kernel's wheel (IOS6LeoWheel.h) while SpringBoard starts again. 1 = turn, 0 = stop.
 * Only that program may write. It stops with the program, and after 60 s in any case.
 */
extern void ios6leo_wheel_respring(int on);
static volatile pid_t leo_wheel_pid;
static void
leo_wheel_exit(pid_t pid)
{
	if (leo_wheel_pid && leo_wheel_pid == pid) {
		leo_wheel_pid = 0;
		ios6leo_wheel_respring(0);
	}
}
static int
sysctl_leowheel(__unused struct sysctl_oid *oidp, __unused void *arg1, __unused int arg2, struct sysctl_req *req)
{
	int value = leo_wheel_pid != 0, error;
	char name[MAXCOMLEN + 1];

	if (req->newptr != USER_ADDR_NULL) {
		proc_selfname(name, sizeof(name));
		if (strncmp(name, "leo-respring", sizeof(name)) || (leo_wheel_pid && leo_wheel_pid != proc_selfpid()))
			return (EPERM);
		if (req->newlen != sizeof(value))
			return (EINVAL);
		error = SYSCTL_IN(req, &value, sizeof(value));
		if (error)
			return (error);
		if (value != 0 && value != 1)
			return (EINVAL);
		leo_wheel_pid = value ? proc_selfpid() : 0;
		ios6leo_wheel_respring(value);
	}
	return (SYSCTL_OUT(req, &value, sizeof(value)));
}
SYSCTL_PROC(_kern, OID_AUTO, leowheel, CTLTYPE_INT | CTLFLAG_RW | CTLFLAG_ANYBODY | CTLFLAG_LOCKED, NULL, 0, sysctl_leowheel, "I", "");
'''
with open(a.X + S, 'rb') as f:
    old_wheel = f.read().decode().replace('\r\n', '\n')
B = os.path.dirname(H) + r'\out\wheel-b27.h'
if b'ios6leo_wheel_paint' not in old_wheel.encode():
    with open(B, 'w', newline='\n') as f:
        f.write(old_wheel)
with open(B) as f:
    old_wheel = f.read()
with open(H + r'\wheel_new.h') as f:
    new_wheel = f.read()
cut = old_wheel.index('static void ios7lab_wheel_thread')
a.EDITS = [
    (P, '#include "leo_late.h"\n', '#include "leo_late.h"\n' + PAINT),
    (S, old_wheel[cut:], new_wheel),
    (S, 'void ios6leo_wheel_stop(void);\n}\n', 'void ios6leo_wheel_stop(void);\nvoid ios6leo_wheel_paint(unsigned step);                              /* pexpert */\nvoid ios6leo_wheel_respring(int on);\n}\n'),
    (K, 'void leo_back_exit(pid_t pid, int status);\nvoid\n', 'static void leo_wheel_exit(pid_t pid);\nvoid leo_back_exit(pid_t pid, int status);\nvoid\n'),
    (K, '	leo_board_exit(pid, status);\n	leo_switches_exit(pid, status);\n', '	leo_wheel_exit(pid);\n	leo_board_exit(pid, status);\n	leo_switches_exit(pid, status);\n'),
    (K, '/*\n * kern.leowinkey: the Windows key', SYSCTL + '/*\n * kern.leowinkey: the Windows key'),
    (T, 'static void leo_recorder(uint32_t keys,uint64_t now);\n', 'static void leo_recorder(uint32_t keys,uint64_t now);\n#include "IOS6LeoKeyGuard.h"\n'),
    (T, ' ios6leo_physical_power_tick();\n ios6leo_sb_tick();\n', ' leo_guard_beat(&buttonState);\n ios6leo_physical_power_tick();\n ios6leo_sb_tick();\n'),
    (M, 'enum {SMOOTH_OPT=4|16|2|32|64,', 'enum {SMOOTH_OPT=4|16|2,'),
    (M, '32 build, 64 finger wakes (these two: emulator only so far) */', 'without 32 build and 64 finger wakes: these two ran in the emulator only */'),
]
a.main()