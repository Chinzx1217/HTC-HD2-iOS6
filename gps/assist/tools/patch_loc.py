"""patch_loc.py        check only: every place is there exactly once, undo gives the same files back, both patched copies compile (-fsyntax-only)
patch_loc.py text   the places only, no compiler
patch_loc.py go     writes the patch into work\\xnu-hd2 (for the owner of the kernel tree, who holds out\\BUILD.lock; then build as usual)
patch_loc.py undo   takes it out again
Needs statusbar\\kernel\\apply.py (leo_air) in the tree first. Active only with the boot argument leo_loc=1.

Cause: Settings > Privacy > Location Services falls back to off. locationd stores the switch only for a program with the entitlement
com.apple.locationd.authorizeapplications, and lists the apps on that page only for one with com.apple.locationd.status. Apple's own signature of
Settings has both (true), but this port's AppleMobileFileIntegrity service answers "not found" for Settings.
With leo_loc=1 it answers these two, for exactly Apple's unmodified Settings (CodeDirectory hash, original path, user mobile, CS_HARD) and no one else.
Code signing is not touched."""
import ctypes
import os
import subprocess
import sys
import tempfile

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__)))))
X = W + r'\xnu-hd2\xnu'
UBC = X + r'\bsd\kern\ubc_subr.c'
AMFI = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS6LeoPhotoIntegrity.cpp'

EDITS = [
    (UBC, '''	    PE_parse_boot_argn("leo_air", &air, sizeof (air)) && air == 1)
		return 1;
''', '''	    PE_parse_boot_argn("leo_air", &air, sizeof (air)) && air == 1)
		return 1;
	/* leo_loc=1: Settings alone, for its Location Services page */
	if (leo_preferences_is_exact_file(hash) &&
	    PE_parse_boot_argn("leo_loc", &air, sizeof (air)) && air == 1)
		return 1;
'''),
    (AMFI, ''' * In all, every page is checked against the signature (CS_HARD, bsd/kern/ubc_subr.c).
''', ''' * 4. The same Settings file, with leo_loc=1. Granted:
 * com.apple.locationd.authorizeapplications and com.apple.locationd.status, both in
 * its original signature. Why: locationd stores the Location Services switch only for
 * a program with the first, and lists the apps on that page only for the second.
 * In all, every page is checked against the signature (CS_HARD, bsd/kern/ubc_subr.c).
'''),
    (AMFI, ''' if(!light&&!air)return 0;
''', ''' int place=0;if(!PE_parse_boot_argn("leo_loc",&place,sizeof(place))||place!=1)place=0;
 if(!light&&!air&&!place)return 0;
'''),
    (AMFI, ''' OSDictionary *d=OSDictionary::withCapacity(2);
 if(d&&light&&(''', ''' OSDictionary *d=OSDictionary::withCapacity(4);
 if(d&&place&&!helper&&(!d->setObject("com.apple.locationd.authorizeapplications",kOSBooleanTrue)||
        !d->setObject("com.apple.locationd.status",kOSBooleanTrue))){d->release();d=0;}
 if(d&&light&&('''),
]


def build(undo):
    """{path: new text}, or None if there is nothing to do"""
    texts = {p: open(p, 'rb').read() for p in (UBC, AMFI)}
    eol = {p: b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n' for p, t in texts.items()}
    edits = [(p, a.encode().replace(b'\n', eol[p]), b.encode().replace(b'\n', eol[p])) for p, a, b in EDITS]
    done = [texts[p].count(b) == 1 for p, _a, b in edits]
    if any(done) != all(done):
        sys.exit('STOP: the patch is there only in part')
    if done[0] != undo:
        return None
    return swap(texts, edits, undo), texts, edits


def swap(texts, edits, undo):
    texts = dict(texts)
    for p, a, b in edits[::-1] if undo else edits:
        a, b = (b, a) if undo else (a, b)
        if texts[p].count(a) != 1:
            sys.exit('STOP: found %d times in %s: %r' % (texts[p].count(a), os.path.basename(p), a[:70]))
        texts[p] = texts[p].replace(a, b)
    return texts


def compile_check(new):
    """with the kernel's own flags as memory\\syntax.py lists them; it only reads the tree"""
    f = W + r'\memory\syntax.py'
    s = {'__file__': f, '__name__': 'syntax'}
    exec(compile(open(f, encoding='utf-8').read().split('\nbad = 0\n')[0], 'syntax.py', 'exec'), s)
    with tempfile.TemporaryDirectory(prefix='leo-loc-') as d:
        for p, t in new.items():
            name, home, cxx = os.path.basename(p), os.path.dirname(p), p.endswith('.cpp')
            open(os.path.join(d, name), 'wb').write(t)
            more = (['-DDRIVER_PRIVATE', '-DIOMATCHDEBUG=1', '-DIOALLOCDEBUG=1', '-DIOASSERT=0', '-std=gnu++98', '-fapple-kext', '-fno-rtti', '-fno-exceptions'] if cxx else
                    ['-DARCH_PRIVATE', '-DDRIVER_PRIVATE', '-D_KERNEL_BUILD', '-DKERNEL_BUILD', '-DBSD_BUILD', '-DBSD_KERNEL_PRIVATE', '-std=gnu89'])
            part = 'iokit' if cxx else 'bsd'
            r = subprocess.run([s['CLANG'] + ('clang++.exe' if cxx else 'clang.exe'), *s['COMMON'], *s['idents'](part), '-I', d, *s['includes'](part),
                                '-iquote', home, '-include', 'meta_features.h', *more, os.path.join(d, name)],
                               capture_output=True, text=True, errors='replace', cwd=home, creationflags=0x40)
            print('%-28s %s' % (name, 'FAILED' if r.returncode else 'compiles'), r.stderr[:3000])
            if r.returncode:
                sys.exit('STOP: nothing written')


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else ''
    if mode not in ('', 'text', 'go', 'undo'):
        sys.exit(__doc__)
    if mode == '' and os.path.exists(W + r'\out\BUILD.lock'):
        sys.exit('STOP: out\\BUILD.lock is there')
    r = build(mode == 'undo')
    if r is None:
        return print('already done')
    new, old, edits = r
    if mode != 'undo':
        assert swap(new, edits, True) == old, 'undo does not give the same files back'
        print('all %d places fit in 2 files; undo gives the same files back' % len(edits))
    if mode in ('', 'go'):
        compile_check(new)
    if mode in ('go', 'undo'):
        for p, t in new.items():
            open(p, 'wb').write(t)
        return print('written')
    print('nothing written')


if __name__ == '__main__':
    main()
