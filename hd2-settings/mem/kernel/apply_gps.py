"""apply_gps.py [write [my-lock] | undo [my-lock] | out DIR]   sysctl kern.leogps: the switch "GPS (Test)" of the page "HTC HD2".
For the first kernel AFTER B9. Goes on a tree that has gps\\apply.py and kern.leokeys (B8 and later). Without a word: check only.
Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours. Undo puts exactly the old text back.
Anybody may read (no position in it), only root may write: off, or on for at most 15 minutes. Without leo_gps in the boot arguments the node
says "nothing here" and the page hides the part. Nothing starts by itself; the radio is not touched (the calls are those of `gps on`)."""
import os
import sys

K = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(os.path.dirname(K)))
X = W + r'\xnu-hd2\xnu'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
GPS, EX, HEAD = A + 'IOS6LeoGPS.h', X + r'\bsd\kern\kern_exec.c', K + r'\leo_gps.h'
NEW = [A + 'leo_gps.h', X + r'\bsd\kern\leo_gps.h']
COMMAND = '/* gps | gps on [S] | gps sat | gps off | gps auto */\n'
LAST = 'SYSCTL_PROC(_kern, OID_AUTO, leokeys, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_LOCKED, NULL, 0, sysctl_leokeys, "S", "");\n'

EDITS = [
    (GPS, COMMAND, '''/* sysctl kern.leogps (kern_exec.c): the switch of the settings page. The same as `gps on`, but silent. */
#include "leo_gps.h"
typedef char GPSSameStates[GPS_OFF==(int)LEO_GPS_OFF&&GPS_FIX==(int)LEO_GPS_FIX&&GPS_FAILED==(int)LEO_GPS_FAILED?1:-1];
static unsigned gpsPageSeen,gpsPageServed;
extern "C" int ios6leo_gps_set(const struct leo_gps_set *s)
{
 if(!gpsLock||s->on>1U||s->seen>(unsigned)LEO_GPS_SEEN_MAX)return -1;
 IOLockLock(gpsLock);
 const bool on=gps_manual();
 if(s->on&&!on){gpsEmit=0;gpsManualUntil=now_ns()+(uint64_t)LEO_GPS_SECONDS*1000ULL*MS;IOLockWakeup(gpsLock,&gpsNode,false);}
 if(!s->on&&on){gpsManualUntil=0;IOLockWakeup(gpsLock,&gpsNode,false);}
 gpsPageSeen=s->seen;gpsPageServed=1;
 IOLockUnlock(gpsLock);
 return 0;
}
extern "C" void ios6leo_gps_state(struct leo_gps_state *s)
{
 bzero(s,sizeof(*s));s->version=LEO_GPS_VERSION;
 if(!gpsLock)return;
 s->have=(unsigned)LEO_GPS_RECEIVER|(gpsMode==1?(unsigned)LEO_GPS_FOR_IOS:0U);
 IOLockLock(gpsLock);
 const uint64_t now=now_ns(),until=gpsManualUntil;
 s->seen=gpsPageSeen;s->served=gpsPageServed;
 IOLockUnlock(gpsLock);
 if(until>now){s->on=1;s->left=(unsigned)((until-now)/(1000ULL*MS))+1U;}
 s->state=(unsigned)gpsNow.state;s->error=gpsNow.error;
 if(s->state!=(unsigned)LEO_GPS_SEARCHING&&s->state!=(unsigned)LEO_GPS_FIX)return;
 s->seconds=gpsNow.seconds;s->used=fix.used;
 for(unsigned i=0,n=gpsSats;i<n&&i<32U;i++){
  const unsigned db=gpsSat[i].db;s->listed++;if(db)s->heard++;if(db>s->best)s->best=db;
 }
}

''' + COMMAND),
    (EX, LAST, LAST + '''/* kern.leogps: the GPS switch of the settings page (IOS6LeoGPS.h). Same rules; it never holds a position. */
#include "leo_gps.h"
extern int ios6leo_gps_set(const struct leo_gps_set *s);
extern void ios6leo_gps_state(struct leo_gps_state *s);
static int
sysctl_leogps(__unused struct sysctl_oid *oidp, __unused void *arg1, __unused int arg2, struct sysctl_req *req)
{
	struct leo_gps_state out;
	int error;

	if (req->newptr != USER_ADDR_NULL) {
		struct leo_gps_set in;

		if (!kauth_cred_issuser(kauth_cred_get()))
			return (EPERM);
		if (req->newlen != sizeof(in))
			return (EINVAL);
		error = SYSCTL_IN(req, &in, sizeof(in));
		if (error)
			return (error);
		if (in.version != LEO_GPS_VERSION || ios6leo_gps_set(&in))
			return (EINVAL);
	}
	ios6leo_gps_state(&out);
	return (SYSCTL_OUT(req, &out, sizeof(out)));
}
SYSCTL_PROC(_kern, OID_AUTO, leogps, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_LOCKED, NULL, 0, sysctl_leogps, "S", "");
'''),
]


def read(p):
    with open(p, 'rb') as f:
        return f.read()


def build(undo):
    texts, bad = {}, 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
        t = texts.setdefault(path, read(path))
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
    if any(os.path.exists(n) != undo for n in NEW):
        sys.exit('NOTHING WRITTEN: leo_gps.h is ' + ('not ' if undo else 'already ') + 'in the tree')
    texts = build(undo)
    print('all places found;', len(texts) + len(NEW), 'files would change')
    if args[:1] == ['out']:
        os.makedirs(args[1], exist_ok=True)
        for p, t in [*texts.items(), (NEW[0], read(HEAD))]:
            with open(os.path.join(args[1], os.path.basename(p)), 'wb') as f:
                f.write(t)
    elif args[:1] == ['write'] or undo:
        if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
            sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
        for p, t in [*texts.items(), *([] if undo else [(n, read(HEAD)) for n in NEW])]:
            with open(p, 'wb') as f:
                f.write(t)
        for n in NEW if undo else ():
            os.remove(n)
        print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main()
