"""patch_kernel.py        check only: every place is there exactly once, and the patched copy compiles (-fsyntax-only, temporary folder); nothing is written
patch_kernel.py text   the places only, no compiler
patch_kernel.py go     writes the patch into work\\xnu-hd2 (for the owner of the kernel tree, who holds out\\BUILD.lock; then build as usual)
patch_kernel.py undo   takes it out again

Why the kernel: launchctl reads only the start files named in Apple's cache, with the cache's contents. So neither a renamed nor a changed start file can
give locationd our library; the kernel can, at exec, the way it already does it for leo-back.dylib.
What it adds, in kern_exec.c only: /usr/libexec/locationd, started by root, gets DYLD_INSERT_LIBRARIES=/usr/lib/leo-wifiloc.dylib.
  no such file on the card, or leo_wifiloc=0 as boot argument: nothing changes
  locationd crashes within 60 s of a start with the library, or twice later: off until the next boot, locationd is Apple's own again
Code signing is not touched."""
import ctypes
import os
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
PATH = W + r'\xnu-hd2\xnu\bsd\kern\kern_exec.c'

EDITS = [
    ('/* For issetugid(): did the kernel start this program with the library? */\n', r'''/*
 * leo_wifiloc (default 1): locationd starts with leo-wifiloc.dylib, which hands it the
 * scans of our Wi-Fi driver (work/gps/assist). Without the file nothing is added;
 * after a crash soon after the start, or two later ones, it stays off until the next boot.
 */
#define LEO_WIFILOC_PATH "/usr/libexec/locationd"
#define LEO_WIFILOC_FILE "/usr/lib/leo-wifiloc.dylib"
static int leo_wifiloc = -1;
static pid_t leo_wifiloc_pid;
static long leo_wifiloc_since;
static unsigned leo_wifiloc_crashes;

static int
leo_wifiloc_wanted(struct image_params *imgp)
{
	const char *s;
	vnode_t vp = NULLVP;

	if (strncmp(imgp->ip_strings, LEO_WIFILOC_PATH, sizeof(LEO_WIFILOC_PATH)))
		return 0;
	if (leo_wifiloc < 0) {
		int on = 1;
		(void)PE_parse_boot_argn("leo_wifiloc", &on, sizeof(on));
		leo_wifiloc = on == 1;
	}
	if (leo_wifiloc != 1 || !kauth_cred_issuser(vfs_context_ucred(imgp->ip_vfs_context)) || (imgp->ip_flags & (IMGPF_INTERPRET | IMGPF_IS_64BIT)) ||
	    (imgp->ip_origvattr->va_mode & (VSUID | VSGID)) || imgp->ip_argspace < 1024 || imgp->ip_strspace < 1024)
		return 0;
	for (s = imgp->ip_endargv; s < imgp->ip_strendp; s += strlen(s) + 1)
		if (!strncmp(s, "DYLD_", 5))
			return 0;
	if (vnode_lookup(LEO_WIFILOC_FILE, 0, &vp, imgp->ip_vfs_context))
		return 0;
	vnode_put(vp);
	return 1;
}

static void
leo_wifiloc_started(pid_t pid)
{
	struct timeval now;

	microuptime(&now);
	leo_wifiloc_since = now.tv_sec;
	leo_wifiloc_pid = pid;
}

static void
leo_wifiloc_exit(pid_t pid, int status)
{
	struct timeval now;
	int sig = WIFSIGNALED(status) ? WTERMSIG(status) : 0;
	long age;

	if (!leo_wifiloc_pid || pid != leo_wifiloc_pid)
		return;
	leo_wifiloc_pid = 0;
	/* it ends by itself when nobody asks for the place, and is ended when memory is short: not the library's fault */
	if (sig != SIGSEGV && sig != SIGBUS && sig != SIGILL && sig != SIGTRAP && sig != SIGABRT && sig != SIGSYS)
		return;
	microuptime(&now);
	age = now.tv_sec - leo_wifiloc_since;
	if (age < 60 || ++leo_wifiloc_crashes >= 2)
		leo_wifiloc = 0;
	printf("leo-wifiloc: locationd ended after %ld s, signal %d; library %s\n", age, sig, leo_wifiloc ? "stays on" : "off until the next boot");
}

/* For issetugid(): did the kernel start this program with the library? */
'''),
    ('\tleo_search_exit(pid, status);\n', '\tleo_search_exit(pid, status);\n\tleo_wifiloc_exit(pid, status);\n'),
    ('\tif (leo_back_wanted(imgp)) {\n', '''\tif (leo_wifiloc_wanted(imgp)) {
		static const char leo_wifiloc_env[] = "DYLD_INSERT_LIBRARIES=" LEO_WIFILOC_FILE;
		error = exec_add_user_string(imgp, CAST_USER_ADDR_T(leo_wifiloc_env), UIO_SYSSPACE, TRUE);
		if (error)
			goto bad;
		imgp->ip_argspace -= new_ptr_size;
		imgp->ip_envc++;
		leo_wifiloc_started(vfs_context_proc(imgp->ip_vfs_context)->p_pid);
	}
	if (leo_back_wanted(imgp)) {
'''),
]


def changed(s, undo):
    """the new text, or None if there is nothing to do"""
    done = [s.count(b) == 1 for _a, b in EDITS]
    if any(done) != all(done):
        sys.exit('STOP: kern_exec.c is patched only in part')
    if done[0] != undo:
        return None
    for a, b in EDITS[::-1] if undo else EDITS:
        a, b = (b, a) if undo else (a, b)
        if s.count(a) != 1:
            sys.exit('STOP: found %d times: %s' % (s.count(a), a[:70].strip()))
        s = s.replace(a, b)
    return s


def compile_check(data):
    """search-smooth's own check, which also compiles the unchanged neighbour file; it only reads the tree"""
    model = open(W + r'\search-smooth\tools\patch_kernel.py', encoding='utf-8').read()
    assert model.rstrip().endswith('\nmain()')
    names = {'__file__': W + r'\search-smooth\tools\patch_kernel.py', '__name__': 'model'}
    exec(compile(model.rstrip()[:-len('main()')], 'patch_kernel.py', 'exec'), names)
    names['compile_check']([(PATH, data)])


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else ''
    if mode not in ('', 'text', 'go', 'undo'):
        sys.exit(__doc__)
    if mode == '' and os.path.exists(W + r'\out\BUILD.lock'):
        sys.exit('STOP: out\\BUILD.lock is there')
    old = open(PATH, 'rb').read().decode('utf-8')
    new = changed(old, mode == 'undo')
    if new is None:
        return print('already done')
    if mode != 'undo':
        assert changed(new, True) == old, 'undo does not give the same file back'
        print('kern_exec.c: all %d places fit; undo gives the same file back' % len(EDITS))
    if mode in ('', 'go'):
        compile_check(new.encode('utf-8'))
    if mode in ('go', 'undo'):
        open(PATH, 'wb').write(new.encode('utf-8'))
        return print('written')
    print('nothing written')


if __name__ == '__main__':
    main()
