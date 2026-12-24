"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   airplane mode: Settings may save its switch (boot argument leo_air=1).
Without a word: check only. Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours.
Undo puts exactly the old text back. Places are found by their text, so other changes to the same files do not matter.

Cause: Apple's SCHelper asks the kernel (AppleMobileFileIntegrity service) whether Settings may write com.apple.radios.plist.
Settings has that entitlement in Apple's own signature, but this port's service answers only for a few listed files and says
"not found" for Settings, so SCHelper refuses (error 1003) and airplane mode is never saved.

With leo_air=1 the service answers for exactly one program: Apple's unmodified Settings (CodeDirectory hash as already listed in
leo_notify_identity.h, original path, user mobile, every page checked = CS_HARD). It gets one of its own signed entitlements, cut
down to the one file: SCPreferences-write-access = [com.apple.radios.plist]. Every other program is answered as before.
Without leo_air=1 nothing changes. leo_led=2 keeps its meaning and does not include this."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
X = W + r'\xnu-hd2\xnu'
UBC = X + r'\bsd\kern\ubc_subr.c'
AMFI = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS6LeoPhotoIntegrity.cpp'

# (file, old text, new text)
EDITS = [
    (UBC, '''	int light = 0;
	if (!leo_notify_is_exact_file(hash) && !leo_preferences_is_exact_file(hash))
		return 0;
	return PE_parse_boot_argn("leo_led", &light, sizeof (light)) && light == 2;
''', '''	int light = 0, air = 0;
	if (!leo_notify_is_exact_file(hash) && !leo_preferences_is_exact_file(hash))
		return 0;
	/* leo_air=1: Settings alone, for its airplane mode switch */
	if (leo_preferences_is_exact_file(hash) &&
	    PE_parse_boot_argn("leo_air", &air, sizeof (air)) && air == 1)
		return 1;
	return PE_parse_boot_argn("leo_led", &light, sizeof (light)) && light == 2;
'''),
    (AMFI, ''' * In both, every page is checked against the signature (CS_HARD, bsd/kern/ubc_subr.c).
''', ''' * 3. The same Settings file, with leo_air=1. Granted:
 * com.apple.SystemConfiguration.SCPreferences-write-access for com.apple.radios.plist
 * only; its original signature has that file (and others) in the list. Why: Apple's
 * SCHelper saves the airplane mode switch only for a program with it.
 * In all, every page is checked against the signature (CS_HARD, bsd/kern/ubc_subr.c).
'''),
    (AMFI, ''' int light=0;if(!PE_parse_boot_argn("leo_led",&light,sizeof(light))||light!=2)return 0;
''', ''' int light=0,air=0;if(!PE_parse_boot_argn("leo_led",&light,sizeof(light))||light!=2)light=0;
 if(!PE_parse_boot_argn("leo_air",&air,sizeof(air))||air!=1)air=0;
 if(!light&&!air)return 0;
'''),
    (AMFI, ''' bool helper=blob&&leo_notify_is_exact_file(blob->csb_sha1),same=helper''',
     ''' bool helper=light&&blob&&leo_notify_is_exact_file(blob->csb_sha1),same=helper'''),
    (AMFI, ''' OSDictionary *d=OSDictionary::withCapacity(2);
 if(d&&((helper&&!d->setObject("com.apple.bulletinboard.observer",kOSBooleanTrue))||
        !d->setObject("com.apple.bulletinboard.settings",kOSBooleanTrue))){d->release();d=0;}
''', ''' OSDictionary *d=OSDictionary::withCapacity(2);
 if(d&&light&&((helper&&!d->setObject("com.apple.bulletinboard.observer",kOSBooleanTrue))||
        !d->setObject("com.apple.bulletinboard.settings",kOSBooleanTrue))){d->release();d=0;}
 if(d&&air&&!helper){
  OSString *file=OSString::withCString("com.apple.radios.plist");OSArray *files=file?OSArray::withCapacity(1):0;
  if(!files||!files->setObject(file)||!d->setObject("com.apple.SystemConfiguration.SCPreferences-write-access",files)){d->release();d=0;}
  if(files)files->release();if(file)file->release();
 }
'''),
]


def build(undo):
    texts, bad = {}, 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
        if path not in texts:
            with open(path, 'rb') as f:
                texts[path] = f.read()
        t = texts[path]
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and t.count(b)):
            print('NO SINGLE MATCH', os.path.basename(path), t.count(a), repr(old[:70]))
            bad = 1
            continue
        texts[path] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return texts


def main():
    args = sys.argv[1:]
    if args and args[0] not in ('write', 'undo', 'out') or args[:1] == ['out'] and len(args) != 2:
        sys.exit(__doc__)
    undo = args[:1] == ['undo']
    texts = build(undo)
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
        print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main()
