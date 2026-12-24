"""patch_kernel.py            check only: every place is there exactly once (or the patch is already in), the patched copies
                              compile with the kernel's own flags (-fsyntax-only, in a temporary folder); nothing is written
patch_kernel.py go         writes the patch into work/xnu-hd2 (take out/BUILD.lock first, then build as usual)
patch_kernel.py undo       takes it out again
patch_kernel.py kernel FILE   does this finished mach_kernel or zImage accept out/leo-search.dylib?

Why the kernel: SpringBoard is under the port's code pinning (security/leo_photos_integrity.c). Code of any file that is not
on its list is refused inside SpringBoard, so our library could not run there at all, whatever loads it.
What it adds:
  leo_photos_integrity.c  /usr/lib/leo-search.dylib becomes one more entry of the list, by its exact SHA-256 and code hash. It is
                          the only entry that may be missing or wrong: then it is simply not trusted and all the rest goes on.
  kern_exec.c             SpringBoard starts with the library only if the file on the card passed that check at this boot.
     leo_search=0         boot argument: never
     guard                SpringBoard ends within 60 s of a start with the library: off until the next boot.
                          Later: off after the second crash."""
import os
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
X = W + r'\xnu-hd2\xnu'
IDENTITY = W + r'\search-smooth\out\leo_search_identity.h'
HEADER = X + r'\security\leo_search_identity.h'

EXEC = [
    ('/* For issetugid(): did the kernel start this program with the library? */\n', r'''/*
 * leo_search (default 1): SpringBoard starts with leo-search.dylib, which keeps the
 * keyboard's work out of the swipe to and from the search page. Only the file whose
 * hash passed at boot is named (security/leo_photos_integrity.c); without it, with
 * leo_search=0 or after a crash SpringBoard starts as Apple made it.
 */
extern int leo_photos_search_verified(void);
#define LEO_SEARCH_PATH "/System/Library/CoreServices/SpringBoard.app/SpringBoard"
#define LEO_SEARCH_EARLY 60	/* seconds */
static int leo_search = -1;
static pid_t leo_search_pid;
static long leo_search_since;
static unsigned leo_search_crashes;

static int
leo_search_wanted(struct image_params *imgp)
{
	const char *s;

	if (strncmp(imgp->ip_strings, LEO_SEARCH_PATH, sizeof(LEO_SEARCH_PATH)))
		return 0;
	if (leo_search < 0) {
		int on = 1;
		(void)PE_parse_boot_argn("leo_search", &on, sizeof(on));
		leo_search = on == 1;
	}
	if (leo_search != 1 || !leo_photos_search_verified() || (imgp->ip_flags & (IMGPF_INTERPRET | IMGPF_IS_64BIT)) ||
	    imgp->ip_argspace < 1024 || imgp->ip_strspace < 1024)
		return 0;
	for (s = imgp->ip_endargv; s < imgp->ip_strendp; s += strlen(s) + 1)
		if (!strncmp(s, "DYLD_", 5))
			return 0;
	return 1;
}

static void
leo_search_started(pid_t pid)
{
	struct timeval now;

	microuptime(&now);
	leo_search_since = now.tv_sec;
	leo_search_pid = pid;
}

static void
leo_search_exit(pid_t pid, int status)
{
	struct timeval now;
	int sig = WIFSIGNALED(status) ? WTERMSIG(status) : 0;
	long age;

	if (!leo_search_pid || pid != leo_search_pid)
		return;
	leo_search_pid = 0;
	microuptime(&now);
	age = now.tv_sec - leo_search_since;
	if (age < LEO_SEARCH_EARLY)
		leo_search = 0;
	else if ((sig == SIGSEGV || sig == SIGBUS || sig == SIGILL || sig == SIGTRAP || sig == SIGABRT || sig == SIGSYS || sig == SIGKILL) &&
	    ++leo_search_crashes >= 2)
		leo_search = 0;
	printf("leo-search: SpringBoard ended after %ld s, signal %d; library %s\n", age, sig, leo_search ? "stays on" : "off until the next boot");
}

/* For issetugid(): did the kernel start this program with the library? */
'''),
    ('	unsigned i;\n\n	if (leo_back_key == 1)\n', '	unsigned i;\n\n	if (leo_search_pid && pid == leo_search_pid)\n		return 1;\n	if (leo_back_key == 1)\n'),
    ('	long age;\n\n	if (leo_back_key != 1)\n		return;\n', '	long age;\n\n	leo_search_exit(pid, status);\n	if (leo_back_key != 1)\n		return;\n'),
    ('	if (leo_back_wanted(imgp)) {\n', '''	if (leo_search_wanted(imgp)) {
		static const char leo_search_env[] = "DYLD_INSERT_LIBRARIES=/usr/lib/leo-search.dylib";
		error = exec_add_user_string(imgp, CAST_USER_ADDR_T(leo_search_env), UIO_SYSSPACE, TRUE);
		if (error)
			goto bad;
		imgp->ip_argspace -= new_ptr_size;
		imgp->ip_envc++;
		leo_search_started(vfs_context_proc(imgp->ip_vfs_context)->p_pid);
	}
	if (leo_back_wanted(imgp)) {
'''),
]
PIN = [
    ('#include "leo_photos_sb_dependencies.inc"\n', '#include "leo_photos_sb_dependencies.inc"\n#include "leo_search_identity.h"\n'),
    ('LEO_SEAL_COUNT=LEO_SB_START+LEO_SB_DEPENDENCY_COUNT,', 'LEO_SEARCH=LEO_SB_START+LEO_SB_DEPENDENCY_COUNT,LEO_SEAL_COUNT=LEO_SEARCH+1,'),
    ('#include "leo_photos_sb_seals.inc"\n};\n', '''#include "leo_photos_sb_seals.inc"
 ,{LEO_SEARCH_FILE,0,0,0,0,0} /* ours, for SpringBoard; the only one that may be missing or wrong */
};
int leo_photos_search_verified(void);
int leo_photos_search_verified(void)
{return leo_seals[LEO_SEARCH].verified&&leo_photos_integrity_ready()==1;}
'''),
    ('leo_equal(hash,leo_sb_dependencies[i].cdhash,20))return 1;\n return 0;\n', 'leo_equal(hash,leo_sb_dependencies[i].cdhash,20))return 1;\n return leo_equal(hash,leo_search_cdhash,20);\n'),
    ('  error=vnode_lookup(leo_seals[i].path,0,&held[i],context);if(error)goto done;\n', '''  error=vnode_lookup(leo_seals[i].path,0,&held[i],context);
  if(i==LEO_SEARCH&&(error||vnode_vtype(held[i])!=VREG)){
   if(!error)vnode_put(held[i]);
   held[i]=0;error=0;continue;}
  if(error)goto done;
'''),
    ('if((error=leo_check_unmapped(held[i])))goto done;\n', 'if(held[i]&&(error=leo_check_unmapped(held[i])))goto done;\n'),
    ('  const unsigned char *expected;off_t exact=-1;\n', '  const unsigned char *expected;off_t exact=-1;\n  if(!held[i])continue;\n'),
    ('  else {expected=leo_sb_dependencies[i-LEO_SB_START].sha256;', '  else if(i==LEO_SEARCH){expected=leo_search_sha256;exact=LEO_SEARCH_BYTES;}\n  else {expected=leo_sb_dependencies[i-LEO_SB_START].sha256;'),
    ('  if(error)goto done;\n  OSMemoryBarrier();leo_seals[i].verified=1;\n', '  if(error&&i==LEO_SEARCH&&!leo_revoked){printf("leo-search: another file (%d), not used\\n",error);error=0;continue;}\n  if(error)goto done;\n  OSMemoryBarrier();leo_seals[i].verified=1;\n'),
]
EDITS = [(X + r'\bsd\kern\kern_exec.c', EXEC), (X + r'\security\leo_photos_integrity.c', PIN)]


def changed(undo=False):
    out = []
    for path, edits in EDITS:
        s = open(path, 'rb').read().decode('utf-8')
        done = [s.count(new) == 1 for _old, new in edits]
        if all(done) != any(done):
            sys.exit('STOP: %s is patched only in part' % path)
        if done[0] != undo:
            out.append((path, None))
            continue
        for old, new in edits[::-1] if undo else edits:
            a, b = (new, old) if undo else (old, new)
            if s.count(a) != 1:
                sys.exit('STOP: %s: found %d times: %s' % (path, s.count(a), a[:70].strip()))
            s = s.replace(a, b)
        out.append((path, s.encode('utf-8')))
    return out


def compile_check(files):
    """the flags are those of memory/syntax.py, which only reads the tree"""
    text = open(W + r'\memory\syntax.py', encoding='utf-8').read().split('\nbad = 0\n')[0]
    flags = {'__file__': W + r'\memory\syntax.py', '__name__': 'syntax'}
    exec(compile(text, 'syntax.py', 'exec'), flags)
    x = flags['X']
    with tempfile.TemporaryDirectory(prefix='leo-search-') as d:
        open(d + r'\leo_search_identity.h', 'wb').write(open(IDENTITY, 'rb').read())
        for path, data in files:
            name = os.path.basename(path)
            open(os.path.join(d, name), 'wb').write((data or open(path, 'rb').read()).replace(b'"../iokit/', b'"%s/iokit/' % x.encode()))
            component = 'bsd' if 'bsd' in path.split('\\') else 'security'
            home = os.path.dirname(path)
            r = subprocess.run([flags['CLANG'] + 'clang.exe', *flags['COMMON'], *flags['idents'](component), '-I', d, *flags['includes'](component),
                                '-iquote', home, *(['-I', x + '/bsd', '-DCONFIG_MAX_CLUSTERS=4'] if component == 'security' else []), '-include', 'meta_features.h', '-DARCH_PRIVATE', '-DDRIVER_PRIVATE', '-D_KERNEL_BUILD', '-DKERNEL_BUILD',
                                '-DBSD_BUILD', '-DBSD_KERNEL_PRIVATE', '-std=gnu89', '-Wreturn-type',
                                '-Wunused-function', '-Wunused-variable', os.path.join(d, name)],
                               capture_output=True, text=True, errors='replace', cwd=home, creationflags=0x40)
            print('%-26s %s' % (name, 'compiles' if not r.returncode else 'FAILED'))
            print(''.join(r.stderr[:3000]), end='')
            if r.returncode:
                sys.exit('STOP: nothing written')


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else ''
    if mode == 'kernel':
        import hashlib
        lib = open(W + r'\search-smooth\out\leo-search.dylib', 'rb').read()
        # the code hash is no use here: the compiler turns it into immediates
        ok = hashlib.sha256(lib).digest() in open(sys.argv[2], 'rb').read()
        sys.exit(print('this kernel accepts leo-search.dylib') if ok else 'STOP: this kernel does not know this leo-search.dylib; it would not use it')
    if mode not in ('', 'go', 'undo'):
        sys.exit(__doc__)
    files = changed(mode == 'undo')
    if mode != 'undo':
        compile_check(files)
    for path, data in files:
        print('%s: %s' % (os.path.basename(path), 'already done' if data is None else 'written' if mode else 'fits'))
        if mode and data is not None:
            open(path, 'wb').write(data)
    if mode == 'go':
        open(HEADER, 'wb').write(open(IDENTITY, 'rb').read())
    if mode == 'undo' and os.path.exists(HEADER):
        os.remove(HEADER)
    if not mode:
        print('nothing written')


main()
