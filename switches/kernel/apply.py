"""apply.py check           every place is there exactly once (or the part is in already); both files compile with the kernel's flags; nothing is written
apply.py write           writes it into work/xnu-hd2 (merging agent only)
apply.py undo            takes it out again, the same bytes as before
apply.py kernel FILE     does this finished mach_kernel or zImage accept out/leo-switches.dylib?

/usr/lib/leo-switches.dylib (quick switches beside the app switcher) for SpringBoard, only with boot argument leo_switches=1 (default 0).
  security/leo_photos_integrity.c  one more entry of the list of files that may run in SpringBoard, by its exact SHA-256 and code hash; like
                                   leo-search.dylib it may be missing or wrong: then it is not used and all the rest goes on
  bsd/kern/kern_exec.c             the library is named beside leo-search.dylib in one DYLD_INSERT_LIBRARIES.
                                   SpringBoard ends twice in a row within 60 s with it: off until the next boot. leo-search goes only after
                                   three, so ours is out first. The GPU switch's own restart does not count.
After a new build of the library: `write` again puts the new hashes into the tree."""
import os
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
X = W + r'\xnu-hd2\xnu'
IDENTITY = W + r'\switches\out\leo_switches_identity.h'
HEADER = X + r'\security\leo_switches_identity.h'
LIBRARY = W + r'\switches\out\leo-switches.dylib'

ENV = 'static const char leo_search_env[] = "DYLD_INSERT_LIBRARIES=/usr/lib/leo-search.dylib";\n'
ADD = '''error = exec_add_user_string(imgp, CAST_USER_ADDR_T(leo_search_env), UIO_SYSSPACE, TRUE);
		if (error)
			goto bad;
		imgp->ip_argspace -= new_ptr_size;
		imgp->ip_envc++;
		leo_search_started(vfs_context_proc(imgp->ip_vfs_context)->p_pid);
	}
'''
EXEC = [
    ('''/*
 * leo_wifiloc (default 1): locationd starts with leo-wifiloc.dylib''', r'''/*
 * leo_switches=1 (default 0): SpringBoard starts with leo-switches.dylib too, the quick switches beside the app
 * switcher (work/switches). Only the file whose hash passed at boot is named; two ends in a row within a minute
 * leave it out until the next boot, before leo-search has to go.
 */
extern int leo_photos_switches_verified(void);
#define LEO_SWITCHES_EARLY 60	/* seconds */
static int leo_switches = -1;
static pid_t leo_switches_pid;
static long leo_switches_since;
static unsigned leo_switches_ends;

static int
leo_switches_wanted(struct image_params *imgp)
{
	const char *s;

	if (strncmp(imgp->ip_strings, LEO_SEARCH_PATH, sizeof(LEO_SEARCH_PATH)))
		return 0;
	if (leo_switches < 0) {
		int on = 0;
		(void)PE_parse_boot_argn("leo_switches", &on, sizeof(on));
		leo_switches = on == 1;
	}
	if (leo_switches != 1 || !leo_photos_switches_verified() || (imgp->ip_flags & (IMGPF_INTERPRET | IMGPF_IS_64BIT)) ||
	    imgp->ip_argspace < 1024 || imgp->ip_strspace < 1024)
		return 0;
	for (s = imgp->ip_endargv; s < imgp->ip_strendp; s += strlen(s) + 1)
		if (!strncmp(s, "DYLD_", 5))
			return 0;
	return 1;
}

static void
leo_switches_started(pid_t pid)
{
	struct timeval now;

	microuptime(&now);
	leo_switches_since = now.tv_sec;
	leo_switches_pid = pid;
}

/* before leo_search_exit(), which uses up the mark of the GPU switch */
static void
leo_switches_exit(pid_t pid, int status)
{
	struct timeval now;
	int sig = WIFSIGNALED(status) ? WTERMSIG(status) : 0;
	long age;

	if (!leo_switches_pid || pid != leo_switches_pid)
		return;
	leo_switches_pid = 0;
	microuptime(&now);
	age = now.tv_sec - leo_switches_since;
	if ((sig == SIGTERM || status == 0) && now.tv_sec < leo_search_expected)
		return;
	if (age >= LEO_SWITCHES_EARLY)
		leo_switches_ends = 0;
	else if (++leo_switches_ends >= 2)
		leo_switches = 0;
	printf("leo-switches: SpringBoard ended after %ld s, signal %d; library %s\n", age, sig, leo_switches ? "stays on" : "off until the next boot");
}

/*
 * leo_wifiloc (default 1): locationd starts with leo-wifiloc.dylib'''),
    ('	if ((leo_search_pid && pid == leo_search_pid) || ', '	if ((leo_search_pid && pid == leo_search_pid) || (leo_switches_pid && pid == leo_switches_pid) || '),
    ('	leo_search_exit(pid, status);\n', '	leo_switches_exit(pid, status);\n	leo_search_exit(pid, status);\n'),
    ('	if (leo_search_wanted(imgp)) {\n		' + ENV + '		' + ADD, '''	{	/* both libraries in one variable: the loader reads only one */
		static const char leo_search_env[] = "DYLD_INSERT_LIBRARIES=/usr/lib/leo-search.dylib",
		    leo_switches_env[] = "DYLD_INSERT_LIBRARIES=/usr/lib/leo-switches.dylib",
		    leo_board_env[] = "DYLD_INSERT_LIBRARIES=/usr/lib/leo-search.dylib:/usr/lib/leo-switches.dylib";
		int leo_board_search = leo_search_wanted(imgp), leo_board_switches = leo_switches_wanted(imgp);

		if (leo_board_search || leo_board_switches) {
			error = exec_add_user_string(imgp, !leo_board_switches ? CAST_USER_ADDR_T(leo_search_env) :
			    leo_board_search ? CAST_USER_ADDR_T(leo_board_env) : CAST_USER_ADDR_T(leo_switches_env), UIO_SYSSPACE, TRUE);
			if (error)
				goto bad;
			imgp->ip_argspace -= new_ptr_size;
			imgp->ip_envc++;
			if (leo_board_search)
				leo_search_started(vfs_context_proc(imgp->ip_vfs_context)->p_pid);
			if (leo_board_switches)
				leo_switches_started(vfs_context_proc(imgp->ip_vfs_context)->p_pid);
		}
	}
'''),
]
PIN = [
    ('#include "leo_search_identity.h"\n', '#include "leo_search_identity.h"\n#include "leo_switches_identity.h"\n'),
    ('LEO_SEAL_COUNT=LEO_SEARCH+1,', 'LEO_SWITCHES=LEO_SEARCH+1,LEO_SEAL_COUNT=LEO_SWITCHES+1,'),
    (' ,{LEO_SEARCH_FILE,0,0,0,0,0} /* ours, for SpringBoard; the only one that may be missing or wrong */\n',
     ' ,{LEO_SEARCH_FILE,0,0,0,0,0} /* ours, for SpringBoard; these two may be missing or wrong */\n ,{LEO_SWITCHES_FILE,0,0,0,0,0}\n'),
    ('{return leo_seals[LEO_SEARCH].verified&&leo_photos_integrity_ready()==1;}\n', '''{return leo_seals[LEO_SEARCH].verified&&leo_photos_integrity_ready()==1;}
int leo_photos_switches_verified(void);
int leo_photos_switches_verified(void)
{return leo_seals[LEO_SWITCHES].verified&&leo_photos_integrity_ready()==1;}
'''),
    (' return leo_equal(hash,leo_search_cdhash,20);\n', ' return leo_equal(hash,leo_search_cdhash,20)||leo_equal(hash,leo_switches_cdhash,20);\n'),
    ('  if(i==LEO_SEARCH&&(error||', '  if(i>=LEO_SEARCH&&(error||'),
    ('expected=leo_search_sha256;exact=LEO_SEARCH_BYTES;}\n', 'expected=leo_search_sha256;exact=LEO_SEARCH_BYTES;}\n  else if(i==LEO_SWITCHES){expected=leo_switches_sha256;exact=LEO_SWITCHES_BYTES;}\n'),
    ('  if(error&&i==LEO_SEARCH&&!leo_revoked){printf("leo-search: another file (%d), not used\\n",error);',
     '  if(error&&i>=LEO_SEARCH&&!leo_revoked){printf("%s: another file (%d), not used\\n",leo_seals[i].path,error);'),
]
EDITS = [(X + r'\bsd\kern\kern_exec.c', EXEC), (X + r'\security\leo_photos_integrity.c', PIN)]


def changed(undo=False):
    """[(path, new bytes or None when it is so already)]"""
    out = []
    for path, edits in EDITS:
        with open(path, 'rb') as f:
            s = f.read().decode('utf-8')
        there = [s.count(new) == 1 for _old, new in edits]
        if all(there) != any(there):
            sys.exit('STOP: %s has only a part of it: %s' % (path, there))
        if all(there) != undo:
            out.append((path, None))
            continue
        for old, new in edits[::-1] if undo else edits:
            a, b = (new, old) if undo else (old, new)
            if s.count(a) != 1:
                sys.exit('STOP: %s: found %d times: %s' % (path, s.count(a), a[:80].strip()))
            s = s.replace(a, b)
        out.append((path, s.encode('utf-8')))
    return out


def compile_check(files):
    """flags of memory/syntax.py, which only reads the tree"""
    with open(W + r'\memory\syntax.py', encoding='utf-8') as f:
        text = f.read().split('\nbad = 0\n')[0]
    flags = {'__file__': W + r'\memory\syntax.py', '__name__': 'syntax'}
    exec(compile(text, 'syntax.py', 'exec'), flags)
    x = flags['X']
    with tempfile.TemporaryDirectory(prefix='leo-switches-') as d:
        with open(IDENTITY, 'rb') as f, open(d + r'\leo_switches_identity.h', 'wb') as g:
            g.write(f.read())
        for path, data in files:
            name, home = os.path.basename(path), os.path.dirname(path)
            if data is None:
                with open(path, 'rb') as f:
                    data = f.read()
            with open(os.path.join(d, name), 'wb') as f:
                f.write(data.replace(b'"../iokit/', b'"%s/iokit/' % x.encode()))
            part = 'bsd' if 'bsd' in path.split('\\') else 'security'
            r = subprocess.run([flags['CLANG'] + 'clang.exe', *flags['COMMON'], *flags['idents'](part), '-I', d, *flags['includes'](part), '-iquote', home,
                                *(['-I', x + '/bsd', '-DCONFIG_MAX_CLUSTERS=4'] if part == 'security' else []), '-include', 'meta_features.h', '-DARCH_PRIVATE',
                                '-DDRIVER_PRIVATE', '-D_KERNEL_BUILD', '-DKERNEL_BUILD', '-DBSD_BUILD', '-DBSD_KERNEL_PRIVATE', '-std=gnu89', '-Wreturn-type',
                                '-Wunused-function', '-Wunused-variable', os.path.join(d, name)],
                               capture_output=True, text=True, errors='replace', cwd=home, creationflags=0x40)
            print('%-26s %s' % (name, 'compiles' if not r.returncode else 'FAILED'))
            print(r.stderr[:3000], end='')
            if r.returncode:
                sys.exit('STOP: nothing written')


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else ''
    if mode == 'kernel' and len(sys.argv) == 3:
        import hashlib
        with open(LIBRARY, 'rb') as f, open(sys.argv[2], 'rb') as g:
            ok = hashlib.sha256(f.read()).digest() in g.read()
        sys.exit(print('this kernel accepts leo-switches.dylib') if ok else 'STOP: this kernel does not know this leo-switches.dylib; it would not use it')
    if mode not in ('check', 'write', 'undo'):
        sys.exit(__doc__)
    if mode != 'check' and os.path.exists(W + r'\out\BUILD.lock'):
        sys.exit('BUILD.lock: a build is running')
    files = changed(mode == 'undo')
    if mode != 'undo':
        compile_check(files)
    for path, data in files:
        print('%s: %s' % (os.path.basename(path), 'already so' if data is None else 'fits' if mode == 'check' else 'written'))
        if mode != 'check' and data is not None:
            with open(path, 'wb') as f:
                f.write(data)
    if mode == 'write':
        with open(IDENTITY, 'rb') as f, open(HEADER, 'wb') as g:
            g.write(f.read())
        print('leo_switches_identity.h: written')
    if mode == 'undo' and os.path.exists(HEADER):
        os.remove(HEADER)
    if mode == 'check':
        print('nothing written')


if __name__ == '__main__':
    main()
