"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   leo_weather_loc=1 for the kernel. Without a word: check and compile only, nothing written.
Needs Bluetooth's leo_bt_identity.h and the camera's second stage in the tree. `my-lock` = out\\BUILD.lock is yours.
Without leo_weather_loc=1 nothing changes for any program.

With it, only for Apple's own unmodified Weather (path and CodeDirectory hash):
  IOS6LeoPhotoIntegrity.cpp  locationd is told of com.apple.locationd.effective_bundle, which is in Weather's own signature.
                             Without it locationd refuses Weather's registration: no question, no position.
  ubc_subr.c                 every page is checked against the signature (CS_HARD), as for the other exceptions
  kern_exec.c                Weather starts with leo-weather-place.dylib if that is installed; after two crashes as Apple made it
It is no permission: that is still the owner's answer to iOS's own question, and the Location Services switch."""
import os
import subprocess
import sys
import tempfile

sys.dont_write_bytecode = True
P = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(P))
X = W + r'\xnu-hd2\xnu'
TRUST = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS6LeoPhotoIntegrity.cpp'
UBC, EXEC = X + r'\bsd\kern\ubc_subr.c', X + r'\bsd\kern\kern_exec.c'
NAME = 'leo_weather_identity.h'
HEADERS = [X + r'\bsd\sys' + '\\' + NAME, X + r'\BUILD\obj\EXPORT_HDRS\bsd\sys' + '\\' + NAME]   # the second as leo_bt_identity.h has it
HASH = '27d13e69fb1af000994e70130e4a82e58f30b79f'
IDENTITY = '''#ifndef LEO_WEATHER_IDENTITY_H
#define LEO_WEATHER_IDENTITY_H
/* Apple's own Weather of iOS 6.1.6: path and CodeDirectory hash (work/weather/place/apply.py) */
#include <sys/leo_notify_identity.h>
#define LEO_WEATHER_PATH "/Applications/Weather.app/Weather"
static const volatile unsigned char kLeoWeatherHash[20] = {%s};
static inline int leo_weather_is_exact_file(const unsigned char *hash) { return leo_exact_hash(hash, kLeoWeatherHash); }
#endif
''' % ','.join('0x' + HASH[i:i + 2] for i in range(0, 40, 2))

EDITS = [  # file, text that is there, text that takes its place
    (TRUST, '#include <sys/leo_bt_identity.h>\n', '#include <sys/leo_bt_identity.h>\n#include <sys/leo_weather_identity.h>\n'),
    (TRUST, ''' * In all, every page is checked against the signature (CS_HARD, bsd/kern/ubc_subr.c).
''', ''' * 6. Apple's own, unmodified Weather app, with leo_weather_loc=1. Granted:
 * com.apple.locationd.effective_bundle, as in its original signature. Why: Weather registers at
 * locationd in the name of Weather.framework, and locationd refuses that without it. It is no
 * permission: iOS still asks the owner, and Location Services has to be on.
 * In all, every page is checked against the signature (CS_HARD, bsd/kern/ubc_subr.c).
'''),
    (TRUST, ' bool settings=light||air||place;if(!settings&&!keys)return 0;\n',
     ' int sky=0;if(!PE_parse_boot_argn("leo_weather_loc",&sky,sizeof(sky))||sky!=1)sky=0;\n'
     ' bool settings=light||air||place;if(!settings&&!keys&&!sky)return 0;\n'),
    (TRUST, '  same=helper||server||(settings&&', '  weather=sky&&blob&&leo_weather_is_exact_file(blob->csb_sha1),\n  same=helper||server||weather||(settings&&'),
    (TRUST, 'server?LEO_BTSERVER_PATH:LEO_PREFERENCES_PATH', 'server?LEO_BTSERVER_PATH:weather?LEO_WEATHER_PATH:LEO_PREFERENCES_PATH'),
    (TRUST, ' OSDictionary *d=OSDictionary::withCapacity(4);\n', ''' OSDictionary *d=OSDictionary::withCapacity(4);
 if(weather){
  if(d&&!d->setObject("com.apple.locationd.effective_bundle",kOSBooleanTrue)){d->release();d=0;}
  return d;
 }
'''),
    (UBC, '#include <sys/leo_bt_identity.h>\n', '#include <sys/leo_bt_identity.h>\n#include <sys/leo_weather_identity.h>\n'),
    (UBC, '''	if (!leo_notify_is_exact_file(hash) && !leo_preferences_is_exact_file(hash))
''', '''	/* leo_weather_loc=1: Weather, which may then register at locationd */
	if (leo_weather_is_exact_file(hash))
		return PE_parse_boot_argn("leo_weather_loc", &air, sizeof (air)) && air == 1;
	if (!leo_notify_is_exact_file(hash) && !leo_preferences_is_exact_file(hash))
'''),
    (EXEC, '''/* For issetugid(): did the kernel start this program with the library? */
''', '''/*
 * leo_weather_loc=1 (default 0): Weather starts with leo-weather-place.dylib, which uses the last place when no new
 * position comes (work/weather/place). Without the file, or after two crashes, it starts as Apple made it.
 */
#define LEO_WEATHER_FILE "/usr/lib/leo-weather-place.dylib"
#define LEO_WEATHER_APP "/Applications/Weather.app/Weather"
static pid_t leo_weather_pid;
static unsigned leo_weather_crashes;

static int
leo_weather_wanted(struct image_params *imgp)
{
	int on = 0;
	const char *s;
	vnode_t vp = NULLVP;

	if (strncmp(imgp->ip_strings, LEO_WEATHER_APP, sizeof(LEO_WEATHER_APP)) || leo_weather_crashes >= 2 ||
	    !PE_parse_boot_argn("leo_weather_loc", &on, sizeof(on)) || on != 1)
		return 0;
	if ((imgp->ip_flags & (IMGPF_INTERPRET | IMGPF_IS_64BIT)) || (imgp->ip_origvattr->va_mode & (VSUID | VSGID)) ||
	    imgp->ip_argspace < 1024 || imgp->ip_strspace < 1024)
		return 0;
	for (s = imgp->ip_endargv; s < imgp->ip_strendp; s += strlen(s) + 1)
		if (!strncmp(s, "DYLD_", 5))
			return 0;
	if (vnode_lookup(LEO_WEATHER_FILE, 0, &vp, imgp->ip_vfs_context))
		return 0;
	vnode_put(vp);
	return 1;
}

static void
leo_weather_exit(pid_t pid, int status)
{
	int sig = WIFSIGNALED(status) ? WTERMSIG(status) : 0;

	if (!leo_weather_pid || pid != leo_weather_pid)
		return;
	leo_weather_pid = 0;
	if (sig == SIGSEGV || sig == SIGBUS || sig == SIGILL || sig == SIGTRAP || sig == SIGABRT || sig == SIGSYS)
		printf("leo-weather: Weather ended with signal %d; library %s\\n", sig, ++leo_weather_crashes < 2 ? "stays on" : "off until the next boot");
}

/* For issetugid(): did the kernel start this program with the library? */
'''),
    (EXEC, '(leo_camera_pid && pid == leo_camera_pid))\n', '(leo_camera_pid && pid == leo_camera_pid) ||\n	    (leo_weather_pid && pid == leo_weather_pid))\n'),
    (EXEC, '	leo_camera_exit(pid, status);\n', '	leo_camera_exit(pid, status);\n	leo_weather_exit(pid, status);\n'),
    (EXEC, '	} else if (leo_back_wanted(imgp)) {\n', '''	} else if (leo_weather_wanted(imgp)) {
		static const char leo_weather_env[] = LEO_BACK_VAR LEO_WEATHER_FILE, leo_two_env[] = LEO_BACK_VAR LEO_WEATHER_FILE ":" LEO_BACK_FILE;

		error = exec_add_user_string(imgp, leo_back_wanted(imgp) ? CAST_USER_ADDR_T(leo_two_env) : CAST_USER_ADDR_T(leo_weather_env), UIO_SYSSPACE, TRUE);
		if (error)
			goto bad;
		imgp->ip_argspace -= new_ptr_size;
		imgp->ip_envc++;
		leo_weather_pid = vfs_context_proc(imgp->ip_vfs_context)->p_pid;
	} else if (leo_back_wanted(imgp)) {
'''),
]


def read(path):
    with open(path, 'rb') as f:
        return f.read()


def put(path, data):
    with open(path, 'wb') as f:
        f.write(data)


def build(undo, texts=None):
    texts, bad = dict(texts or {p: read(p) for p in (TRUST, UBC, EXEC)}), 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
        t = texts[path]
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


def compile_check(new):
    """with the kernel's own flags as memory\\syntax.py lists them; it only reads the tree. No link."""
    f = W + r'\memory\syntax.py'
    s = {'__file__': f, '__name__': 'syntax'}
    sys.path.insert(0, os.path.dirname(f))
    sys.modules.pop('apply', None)
    with open(f, encoding='utf-8') as h:
        exec(compile(h.read().split('\nbad = 0\n')[0], 'syntax.py', 'exec'), s)
    with tempfile.TemporaryDirectory(prefix='leo-place-') as d:
        os.mkdir(d + r'\sys')
        put(d + '\\sys\\' + NAME, IDENTITY.encode())
        for p, t in new.items():
            name, home, cxx = os.path.basename(p), os.path.dirname(p), p.endswith('.cpp')
            put(os.path.join(d, name), t)
            more = (['-DDRIVER_PRIVATE', '-DIOMATCHDEBUG=1', '-DIOALLOCDEBUG=1', '-DIOASSERT=0', '-std=gnu++98', '-fapple-kext', '-fno-rtti', '-fno-exceptions'] if cxx else
                    ['-DARCH_PRIVATE', '-DDRIVER_PRIVATE', '-D_KERNEL_BUILD', '-DKERNEL_BUILD', '-DBSD_BUILD', '-DBSD_KERNEL_PRIVATE', '-std=gnu89'])
            part = 'iokit' if cxx else 'bsd'
            r = subprocess.run([s['CLANG'] + ('clang++.exe' if cxx else 'clang.exe'), *s['COMMON'], *s['idents'](part), *[i for i in s['idents']('bsd') if cxx and 'CONFIG_MAX_CLUSTERS' in i], '-I', d, *s['includes'](part),
                                '-idirafter', X + r'\bsd', '-iquote', home, '-include', 'meta_features.h', *more, os.path.join(d, name)],
                               capture_output=True, text=True, errors='replace', cwd=home, creationflags=0x40)
            print('%-28s %s' % (name, 'FAILED' if r.returncode else 'compiles'), r.stderr[:3000])
            if r.returncode:
                sys.exit('STOP: nothing written')


def main(args):
    if args[:1] not in ([], ['write'], ['undo'], ['out']) or args[:1] == ['out'] and len(args) != 2:
        sys.exit(__doc__)
    undo, header = args[:1] == ['undo'], IDENTITY.encode()
    if any(os.path.exists(h) and read(h) != header or not undo and os.path.exists(h) for h in HEADERS) or undo and not os.path.exists(HEADERS[0]):
        sys.exit('NOTHING WRITTEN: %s is not as expected (%s)' % (NAME, 'not in the tree' if undo else 'already in the tree?'))
    new = build(undo)
    if not undo:
        assert build(True, new) == {p: read(p) for p in new}, 'undo does not give back the files'
        print('all %d places found in 3 files; undo gives every file back byte for byte' % len(EDITS))
    if args[:1] == ['out']:
        os.makedirs(args[1] + r'\sys', exist_ok=True)
        for p, t in [*new.items(), ('sys\\' + NAME, header)]:
            put(os.path.join(args[1], p if p.startswith('sys') else os.path.basename(p)), t)
        return
    if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
    if not undo:
        compile_check(new)
    if not args:
        return print('checked, nothing written')
    for p, t in new.items():
        put(p, t)
    for h in HEADERS:
        if undo and os.path.exists(h):
            os.remove(h)
        elif not undo:
            put(h, header)
    print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main(sys.argv[1:])
