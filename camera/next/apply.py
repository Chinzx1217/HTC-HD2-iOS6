"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   second stage of the camera into the kernel tree. Without a word: check only.
Needs the first stage (camera\\apply.py) in the tree: IOS6LeoCamera.h must be exactly camera\\src's. It is replaced by the version here, and
IOS6LeoCameraDevice.h and hd2cam_abi.h are added. `undo` brings the first stage back. Refuses while out\\BUILD.lock exists; `my-lock` = it is yours.
Places are found by their text. Without leo_camera=1 nothing of it is published or runs."""
import os
import sys

C = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
W = os.path.dirname(C)
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
HID, SER = A + 'IOS7LeoHIDTouch.cpp', W + r'\usb-serial\IOS6LeoUSBSerial.cpp'
EXEC = W + r'\xnu-hd2\xnu\bsd\kern\kern_exec.c'
OLD, K = C + r'\src\IOS6LeoCamera.h', C + r'\next\kernel' + '\\'
CAM, ADDED = 'IOS6LeoCamera.h', ('IOS6LeoCameraDevice.h', 'hd2cam_abi.h')

EDITS = [  # file, text that is there, text that takes its place
    (HID, '#include "IOS6LeoCamera.h" /* serial command only, nothing at boot */\n',
     '#include "IOS6LeoCamera.h" /* serial command, nothing at boot */\n#include "IOS6LeoCameraDevice.h" /* the same for the camera app */\n'),
    (HID, ' ios6leo_register_accel(platform); /* Only with leo_accel=1. */\n',
     ' ios6leo_register_accel(platform); /* Only with leo_accel=1. */\n ios6leo_register_camera(platform); /* Only with leo_camera=1. */\n'),
    (SER, '  usb_printf(" camera [id|count|raw [0-3]|dump]  camera sensor test; off again after each\\n");\n',
     '  usb_printf(" camera [id|power|count|raw [0-3]|dump]  camera sensor test; off again after each\\n");\n'),
    (SER, 'word(rest,"dump",&more)?4:-1;\n', 'word(rest,"dump",&more)?4:word(rest,"power",&more)?5:-1;\n'),
    (SER, '  if(stage<0)usb_printf("usage: camera [id|count|raw [0-3]|dump]\\n");\n', '  if(stage<0)usb_printf("usage: camera [id|power|count|raw [0-3]|dump]\\n");\n'),
    # Apple's Camera app starts with leo-camera.dylib
    (EXEC, '''/* For issetugid(): did the kernel start this program with the library? */
''', '''/*
 * leo_camera=1 (default 0): /Applications/Camera.app starts with leo-camera.dylib, which gives Apple's camera screen the
 * pictures of the HD2's camera (IOS6LeoCameraDevice.h). Without the file, or after two crashes, it starts as Apple made it.
 */
#define LEO_CAMERA_FILE "/usr/lib/leo-camera.dylib"
#define LEO_CAMERA_APP "/Applications/Camera.app/Camera"
static pid_t leo_camera_pid;
static unsigned leo_camera_crashes;

static int
leo_camera_wanted(struct image_params *imgp)
{
	int on = 0;
	const char *s;
	vnode_t vp = NULLVP;

	if (strncmp(imgp->ip_strings, LEO_CAMERA_APP, sizeof(LEO_CAMERA_APP)) || leo_camera_crashes >= 2 ||
	    !PE_parse_boot_argn("leo_camera", &on, sizeof(on)) || on != 1)
		return 0;
	if ((imgp->ip_flags & (IMGPF_INTERPRET | IMGPF_IS_64BIT)) || (imgp->ip_origvattr->va_mode & (VSUID | VSGID)) ||
	    imgp->ip_argspace < 1024 || imgp->ip_strspace < 1024)
		return 0;
	for (s = imgp->ip_endargv; s < imgp->ip_strendp; s += strlen(s) + 1)
		if (!strncmp(s, "DYLD_", 5))
			return 0;
	if (vnode_lookup(LEO_CAMERA_FILE, 0, &vp, imgp->ip_vfs_context))
		return 0;
	vnode_put(vp);
	return 1;
}

static void
leo_camera_exit(pid_t pid, int status)
{
	int sig = WIFSIGNALED(status) ? WTERMSIG(status) : 0;

	if (!leo_camera_pid || pid != leo_camera_pid)
		return;
	leo_camera_pid = 0;
	if (sig == SIGSEGV || sig == SIGBUS || sig == SIGILL || sig == SIGTRAP || sig == SIGABRT || sig == SIGSYS)
		printf("leo-camera: Camera ended with signal %d; library %s\\n", sig, ++leo_camera_crashes < 2 ? "stays on" : "off until the next boot");
}

/* For issetugid(): did the kernel start this program with the library? */
'''),
    (EXEC, '''	if (leo_search_pid && pid == leo_search_pid)
		return 1;
	if (leo_back_key == 1''', '''	if ((leo_search_pid && pid == leo_search_pid) || (leo_camera_pid && pid == leo_camera_pid))
		return 1;
	if (leo_back_key == 1'''),
    (EXEC, '	leo_search_exit(pid, status);\n', '	leo_search_exit(pid, status);\n	leo_camera_exit(pid, status);\n'),
    (EXEC, '''	if (leo_back_wanted(imgp)) {
		static const char leo_back_env[] = LEO_BACK_VAR LEO_BACK_FILE;
		error = exec_add_user_string(imgp, CAST_USER_ADDR_T(leo_back_env), UIO_SYSSPACE, TRUE);
''', '''	if (leo_camera_wanted(imgp)) {	/* both libraries in one variable: the loader reads only one */
		static const char leo_camera_env[] = LEO_BACK_VAR LEO_CAMERA_FILE, leo_both_env[] = LEO_BACK_VAR LEO_CAMERA_FILE ":" LEO_BACK_FILE;

		error = exec_add_user_string(imgp, leo_back_wanted(imgp) ? CAST_USER_ADDR_T(leo_both_env) : CAST_USER_ADDR_T(leo_camera_env), UIO_SYSSPACE, TRUE);
		if (error)
			goto bad;
		imgp->ip_argspace -= new_ptr_size;
		imgp->ip_envc++;
		leo_camera_pid = vfs_context_proc(imgp->ip_vfs_context)->p_pid;	/* no leo_back_started(): a crash here is not leo-back's */
	} else if (leo_back_wanted(imgp)) {
		static const char leo_back_env[] = LEO_BACK_VAR LEO_BACK_FILE;
		error = exec_add_user_string(imgp, CAST_USER_ADDR_T(leo_back_env), UIO_SYSSPACE, TRUE);
'''),
]


def read(path):
    with open(path, 'rb') as f:
        return f.read()


def build(undo):
    texts, bad = {}, 0
    for path, old, new in EDITS:
        t = texts.setdefault(path, read(path))
        end = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', end) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and t.count(b)):
            print('NO SINGLE MATCH', os.path.basename(path), repr(old[:70]))
            bad = 1
            continue
        texts[path] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return texts


def main(args):
    undo = args[:1] == ['undo']
    if not os.path.exists(A + CAM) or read(A + CAM) != read((K + CAM) if undo else OLD):
        sys.exit('NOTHING WRITTEN: the tree does not hold the expected ' + CAM)
    if any(os.path.exists(A + n) != undo for n in ADDED):
        sys.exit('NOTHING WRITTEN: %s: %s in the tree' % (ADDED[0], 'not' if undo else 'already'))
    texts = build(undo)
    texts[A + CAM] = read(OLD if undo else K + CAM)
    if not undo:
        texts.update({A + n: read(K + n) for n in ADDED})
    print('all places found;', len(texts), 'files would change')
    if args[:1] == ['out']:
        os.makedirs(args[1], exist_ok=True)
        for p, t in texts.items():
            with open(os.path.join(args[1], os.path.basename(p)), 'wb') as f:
                f.write(t)
    elif args[:1] == ['write'] or undo:
        if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
            sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
        for p, t in texts.items():
            with open(p, 'wb') as f:
                f.write(t)
        for n in ADDED if undo else ():
            os.remove(A + n)
        print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main(sys.argv[1:])
