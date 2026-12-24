"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   light of the five keys below the screen (GPIO 48), for kernel B7, on top of B6.
Without a word: check only. Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours. Places are found by their text;
"NO SINGLE MATCH" names a place another patch changed, nothing is written then. Undo puts exactly the old text back.
Needs hd2-settings (kern.leohd2) and standby2 in the tree. Three new files: IOS6LeoKeyLight.h, and leo_keys.h twice.

leo_keylight=0   nothing runs, the pin is not touched. Absent = on: plain on and off, 10 s, no effects
kern.leokeys     read: anybody. Write: root, one value (kernel\\leo_keys.h)
keylight         serial: state; `keylight on|off|time N|screen|anim N|in MS|out MS|breath MS|missed 0|1|play|default|notice`"""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
X = W + r'\xnu-hd2\xnu'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
AL, HID, LIGHT, EX = A + 'IOS6LeoAlerts.cpp', A + 'IOS7LeoHIDTouch.cpp', A + 'IOS7LeoBacklight.cpp', X + r'\bsd\kern\kern_exec.c'
SER = W + r'\usb-serial\IOS6LeoUSBSerial.cpp'          # kbuild.ps1 copies it into the tree
K = W + r'\keylight\kernel' + '\\'
NEW = [(A + 'IOS6LeoKeyLight.h', K + 'IOS6LeoKeyLight.h'), (A + 'leo_keys.h', K + 'leo_keys.h'), (X + r'\bsd\kern\leo_keys.h', K + 'leo_keys.h')]

EDITS = [
    (AL, '/* ---- light ---- */\nenum{LED_OFF,', '#include "IOS6LeoKeyLight.h"\n\n/* ---- light ---- */\nenum{LED_OFF,'),
    (AL, '{ledWaiting=false;ledPending=true;}\n', '{ledWaiting=false;ledPending=true;ios6leo_keylight_notice();}\n'),
    (AL, ' vibLock=lock;\n', ' vibLock=lock;\n ios6leo_keylight_start();\n'),
    (HID, '  if(mask&~oldKeys)++leoInputCount;\n', '  if(mask&~oldKeys)++leoInputCount;\n  if(mask&~oldKeys&~12U)ios6leo_keylight_key(); /* not for volume */\n'),
    (HID, 'extern "C" int ios6leo_display_is_dark(void);\n', 'extern "C" int ios6leo_display_is_dark(void);\nextern "C" void ios6leo_keylight_key(void); /* IOS6LeoKeyLight.h */\n'),
    (LIGHT, '    int dark(void) const {return appliedKnown && appliedLevel==0;}\n', '''    int dark(void) const {return appliedKnown && appliedLevel==0;}
    int lit(void) const {return displayOn && !physicalBlank && requestedKnown && requestedLevel && !dark();}
'''),
    (LIGHT, '{if(leoBacklightController)leoBacklightController->retryPhysicalBlank();}\n',
     '{if(leoBacklightController){leoBacklightController->retryPhysicalBlank();ios6leo_keylight_screen(leoBacklightController->lit());}}\n'),
    (LIGHT, 'extern "C" int ios6leo_hardware_backlight(uint32_t level);\n', 'extern "C" int ios6leo_hardware_backlight(uint32_t level);\nextern "C" void ios6leo_keylight_screen(int lit); /* IOS6LeoKeyLight.h */\n'),
    (EX, 'SYSCTL_PROC(_kern, OID_AUTO, leohd2, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_LOCKED, NULL, 0, sysctl_leohd2, "S", "");\n',
     '''SYSCTL_PROC(_kern, OID_AUTO, leohd2, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_LOCKED, NULL, 0, sysctl_leohd2, "S", "");
/* kern.leokeys: the light of the keys below the screen (IOS6LeoKeyLight.h). Same rules. */
#include "leo_keys.h"
extern int ios6leo_keys_set(unsigned key, unsigned value);
extern void ios6leo_keys_state(struct leo_keys_state *s);
static int
sysctl_leokeys(__unused struct sysctl_oid *oidp, __unused void *arg1, __unused int arg2, struct sysctl_req *req)
{
	struct leo_keys_state out;
	int error;

	if (req->newptr != USER_ADDR_NULL) {
		struct leo_keys_set in;

		if (!kauth_cred_issuser(kauth_cred_get()))
			return (EPERM);
		if (req->newlen != sizeof(in))
			return (EINVAL);
		error = SYSCTL_IN(req, &in, sizeof(in));
		if (error)
			return (error);
		if (in.version != LEO_KEYS_VERSION || ios6leo_keys_set(in.key, in.value))
			return (EINVAL);
	}
	ios6leo_keys_state(&out);
	return (SYSCTL_OUT(req, &out, sizeof(out)));
}
SYSCTL_PROC(_kern, OID_AUTO, leokeys, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_LOCKED, NULL, 0, sysctl_leokeys, "S", "");
'''),
    (SER, 'void ios6leo_led_command(unsigned mode,char *out,unsigned cap);\n',
     'void ios6leo_led_command(unsigned mode,char *out,unsigned cap);\nvoid ios6leo_keylight_command(const char *rest,char *out,unsigned cap);\n'),
    (SER, ' }else if(word(line,"led",&rest)){\n', ''' }else if(word(line,"keylight",&rest)){
  char text[560];ios6leo_keylight_command(rest,text,sizeof(text));
  for(const char *p=text;*p;){char part[120];unsigned n=0;while(*p&&n<sizeof(part)-1)part[n++]=*p++;part[n]=0;usb_printf("%s",part);}
 }else if(word(line,"led",&rest)){
'''),
    (SER, '  usb_printf(" standby [log|set N|clear]', '  usb_printf(" keylight [on|off|play|...]  light of the keys below the screen\\n");\n  usb_printf(" standby [log|set N|clear]'),
]


def build(undo=False):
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
    if args[:1] not in ([], ['write'], ['undo'], ['out']) or args[:1] == ['out'] and len(args) != 2:
        sys.exit(__doc__)
    undo = args[:1] == ['undo']
    there = [os.path.exists(n) for n, _ in NEW]
    if undo and not all(there) or not undo and any(there):
        sys.exit('NOTHING WRITTEN: the new files are ' + ('not ' if undo else 'already ') + 'in the tree')
    texts = build(undo)
    print('all places found;', len(texts), 'files would change,', len(NEW), 'new')
    if args[:1] == ['out']:
        os.makedirs(args[1], exist_ok=True)
        for p, t in list(texts.items()) + [(n, open(s, 'rb').read()) for n, s in NEW]:
            with open(os.path.join(args[1], os.path.basename(p)), 'wb') as f:
                f.write(t)
    elif args[:1] == ['write'] or undo:
        if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
            sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
        for p, t in texts.items():
            with open(p, 'wb') as f:
                f.write(t)
        for n, s in NEW:
            if undo:
                os.remove(n)
            else:
                with open(n, 'wb') as f:
                    f.write(open(s, 'rb').read())
        print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main()
