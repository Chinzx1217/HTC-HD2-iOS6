"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   Apple's own Camera app may use the photo library without a question, as its own signature says.
Without a word: check only. Two files and one new header. Works only with leo_camera=1; without it nothing changes.
Why: tccd asks the kernel for the entitlement com.apple.private.tcc.allow. The kernel's list has SpringBoard and Photos, not Camera, so Apple's camera
screen stops with "Application should be allowed to access the photo service, but can't" (signal 6), and our own screen has to ask the owner."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
X = W + r'\xnu-hd2\xnu'
PHO = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS6LeoPhotoIntegrity.cpp'
UBC = X + r'\bsd\kern\ubc_subr.c'
HEAD = X + r'\bsd\sys\leo_camera_identity.h'
HASH = '56b2832984f9dd611d20d208c9b9bfd1c905338e'      # CodeDirectory of /Applications/Camera.app/Camera, iOS 6.1.6
HEADER = '''#ifndef LEO_CAMERA_IDENTITY_H
#define LEO_CAMERA_IDENTITY_H
/* Apple's own Camera app of iOS 6.1.6: path and CodeDirectory hash (work/camera/next3) */
#include <sys/leo_notify_identity.h>
#define LEO_CAMERA_APP_PATH "/Applications/Camera.app/Camera"
static const volatile unsigned char kLeoCameraAppHash[20] = {%s};
static inline int leo_camera_app_is_exact_file(const unsigned char *hash) { return leo_exact_hash(hash, kLeoCameraAppHash); }
#endif
''' % ','.join('0x' + HASH[i:i + 2] for i in range(0, 40, 2))

EDITS = [
    (UBC, '#include <sys/leo_bt_identity.h>\n', '#include <sys/leo_bt_identity.h>\n#include <sys/leo_camera_identity.h>\n'),
    (UBC, '''	if (!leo_notify_is_exact_file(hash) && !leo_preferences_is_exact_file(hash))
''', '''	/* leo_camera=1: Camera, which then gets its photo access */
	if (leo_camera_app_is_exact_file(hash))
		return PE_parse_boot_argn("leo_camera", &air, sizeof (air)) && air == 1;
	if (!leo_notify_is_exact_file(hash) && !leo_preferences_is_exact_file(hash))
'''),
    (PHO, '#include <sys/leo_bt_identity.h>\n', '#include <sys/leo_bt_identity.h>\n#include <sys/leo_camera_identity.h>\n'),
    (PHO, ' * In all, every page is checked', ''' * 6. Apple's own, unmodified Camera, with leo_camera=1. Granted: com.apple.private.tcc.allow for
 * kTCCServicePhotos only; its original signature has that (and the address book) in the list. Why:
 * without it Apple's camera screen ends itself, and every photo needs the owner's permission first.
 * In all, every page is checked'''),
    (PHO, ' bool settings=light||air||place;if(!settings&&!keys)return 0;\n',
     ' int lens=0;if(!PE_parse_boot_argn("leo_camera",&lens,sizeof(lens))||lens!=1)lens=0;\n bool settings=light||air||place;if(!settings&&!keys&&!lens)return 0;\n'),
    (PHO, 'server=keys&&blob&&leo_btserver_is_exact_file(blob->csb_sha1),\n  same=helper||server||(',
     'server=keys&&blob&&leo_btserver_is_exact_file(blob->csb_sha1),\n  photos=lens&&blob&&leo_camera_app_is_exact_file(blob->csb_sha1),\n  same=helper||server||photos||('),
    (PHO, 'server?LEO_BTSERVER_PATH:LEO_PREFERENCES_PATH', 'server?LEO_BTSERVER_PATH:photos?LEO_CAMERA_APP_PATH:LEO_PREFERENCES_PATH'),
    (PHO, ''' if(server){
  OSString *group=OSString::withCString("apple");''', ''' if(server||photos){
  OSString *group=OSString::withCString(photos?"kTCCServicePhotos":"apple");'''),
    (PHO, '!d->setObject("keychain-access-groups",groups)', '!d->setObject(photos?"com.apple.private.tcc.allow":"keychain-access-groups",groups)'),
]


def texts(undo):
    got, bad = {}, 0
    for path, old, new in (EDITS[::-1] if undo else EDITS):
        if path not in got:
            with open(path, 'rb') as f:
                got[path] = f.read()
        t = got[path]
        end = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', end) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and t.count(b)):
            print('NO SINGLE MATCH', os.path.basename(path), repr(old[:70]))
            bad = 1
            continue
        got[path] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    if not undo:
        got[HEAD] = HEADER.encode()
    return got


def main(args):
    what = args[0] if args else 'check'
    if what not in ('check', 'write', 'undo', 'out'):
        sys.exit(__doc__)
    new = texts(what == 'undo')
    if what == 'out':
        os.makedirs(args[1], exist_ok=True)
        for p, t in new.items():
            with open(os.path.join(args[1], os.path.basename(p)), 'wb') as f:
                f.write(t)
    if what in ('write', 'undo'):
        lock = W + r'\out\BUILD.lock'
        if os.path.exists(lock) and (len(args) < 2 or args[1] not in open(lock, errors='replace').read()):
            sys.exit('BUILD.lock belongs to somebody else: ' + open(lock, errors='replace').read())
        for p, t in new.items():
            with open(p, 'wb') as f:
                f.write(t)
        if what == 'undo':
            os.remove(HEAD)
    print(what, 'OK', [os.path.basename(p) for p in new])


if __name__ == '__main__':
    main(sys.argv[1:])
