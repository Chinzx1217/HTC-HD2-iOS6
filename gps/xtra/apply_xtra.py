"""apply_xtra.py [write [my-lock] | undo [my-lock] | out DIR]   GPS: satellite orbit data (XTRA) for the receiver, sysctl kern.leoxtra.
Goes on a tree that has gps\\apply_next.py (B14f and later). Without a word: check only. Refuses while out\\BUILD.lock exists;
`my-lock` = the lock is yours. Undo puts exactly the old text back. Notes: gps\\NOTES-1225.txt.

OFF unless the boot line says leo_gps=5 instead of leo_gps=1 (not one character more). 5 = 1 and: the phone's clock is given to the receiver
(leo_gps_time) and the orbit data too, before the search and also in the middle of one. leo_gps_time=1 alone gives only the time, as before.
 - the kernel opens no connection. The program /usr/sbin/leo-xtra fetches the file and hands it over (root only, form and size checked here).
 - given with client 0xb and call 0x1a of Android's libgps for this phone (leo-gps-rpc.c, leo-gps.c), in parts of 400 bytes.
 - refused or no answer: noted in `gps log`, this file is not tried again, the search goes on exactly as without it.
ALWAYS: a modem error with a positive number at the time call no longer reads as "time given 1".
Reading kern.leoxtra says nothing about a place."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
X = W + r'\xnu-hd2\xnu'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
GPS, MOD, EX = A + 'IOS6LeoGPS.h', A + 'IOS6LeoModem.h', X + r'\bsd\kern\kern_exec.c'
HEADS = (A + 'leo_gps.h', X + r'\bsd\kern\leo_gps.h')

HEAD_OLD = '''	unsigned int spare[3];
};
#endif
'''
HEAD_NEW = '''	unsigned int spare[3];
};
/* sysctl kern.leoxtra: orbit data for the receiver. Read: anybody, struct leo_xtra_state. Write: root only, the file itself.
 * wanted = the receiver searches or has a position because iOS asked for it (so Location Services is on). No position in it. */
enum { LEO_XTRA_VERSION = 1, LEO_XTRA_MIN = 4096, LEO_XTRA_PART = 400, LEO_XTRA_MAX = 255 * 400 };
enum { LEO_XTRA_NONE, LEO_XTRA_WAITS, LEO_XTRA_TAKEN, LEO_XTRA_REFUSED };
struct leo_xtra_state { unsigned int version, have, wanted, state, size, parts; int error; unsigned int spare; };
/* The head of an xtra.bin as the servers send it (seen, not documented): 01, at 11 the size of the file, at 15 the week and at 17 the
 * milliseconds of the week, all with the high byte first. Seconds since 1970, or 0 = not such a file. */
static inline unsigned int leo_xtra_time(const unsigned char *b, unsigned int size)
{
	unsigned int n, week, ms;
	if (size < LEO_XTRA_MIN || size > LEO_XTRA_MAX || b[0] != 1) return 0;
	n = (unsigned int)b[11] << 24 | (unsigned int)b[12] << 16 | (unsigned int)b[13] << 8 | b[14];
	week = (unsigned int)b[15] << 8 | b[16];
	ms = (unsigned int)b[17] << 24 | (unsigned int)b[18] << 16 | (unsigned int)b[19] << 8 | b[20];
	if (n != size || week < 2000 || week > 4000 || ms >= 604800000U) return 0;      /* 1426 for 2450: the form for older receivers */
	return 315964800U + week * 604800U + ms / 1000U;
}
#endif
'''

EDITS = [
    (HEADS[0], HEAD_OLD, HEAD_NEW), (HEADS[1], HEAD_OLD, HEAD_NEW),
    (MOD, '''static int gps_call(uint32_t proc,const uint32_t *args,uint32_t count,uint32_t *result)
{
 uint8_t m[4+40+4*30];uint32_t len=40U+4U*count;uint64_t start=now_ns();
 if(count>30U||!pdsmFound||!chRpc.ready)return -1;
''', '''enum{GPS_ARGS_MAX=432}; /* one packet: 432+40+4+32 is below the router's 512 */
static int gps_call_bytes(uint32_t proc,const uint8_t *args,uint32_t bytes,uint32_t *result)
{
 uint8_t m[4+40+GPS_ARGS_MAX];uint32_t len=40U+bytes;uint64_t start=now_ns();
 if(bytes>(uint32_t)GPS_ARGS_MAX||(bytes&3U)||!pdsmFound||!chRpc.ready)return -1;
'''),
    (MOD, ' for(uint32_t i=0;i<count;i++)putbe(q+40U+4U*i,args[i]);\n gpsWant=xid;', ' for(uint32_t i=0;i<bytes;i++)q[40U+i]=args[i];\n gpsWant=xid;'),
    (MOD, 'static bool gps_serve(void) /* tell the modem', '''static int gps_call(uint32_t proc,const uint32_t *args,uint32_t count,uint32_t *result)
{
 uint8_t b[4*30];if(count>30U)return -1;
 for(uint32_t i=0;i<count;i++)putbe(b+4U*i,args[i]);
 return gps_call_bytes(proc,b,4U*count,result);
}
static bool gps_serve(void) /* tell the modem'''),
    (GPS, ' (void)PE_parse_boot_argn("leo_gps_time",&gpsClock,sizeof(gpsClock));\n', ''' (void)PE_parse_boot_argn("leo_gps_time",&gpsClock,sizeof(gpsClock));
 if(gpsMode==5){gpsMode=1;gpsClock=2;}                          /* 1, the time and the orbit data */
'''),
    (GPS, ' *   leo_gps=2   only the serial command, nothing for iOS\n',
     ' *   leo_gps=2   only the serial command, nothing for iOS\n *   leo_gps=5   as 1, and the receiver gets the time and the orbit data of kern.leoxtra\n'),
    (GPS, 'lines %u, longest stop %u ms, time given %d, error %d\\n",', 'lines %u, longest stop %u ms, time given %d, orbits %d, error %d\\n",'),
    (GPS, 'r->lines,r->gap,r->clock,r->error);', 'r->lines,r->gap,r->clock,r->orbits,r->error);'),
    (GPS, 'struct GPSRun{char who;int error,clock;', 'struct GPSRun{char who;int error,clock,orbits;'),
    (GPS, ' e=gps_call(7,reg,6,&x);if(!e)e=gps_call(9,&gpsClockId,1,&x);\n if(e)return e;\n', ' e=gps_call(7,reg,6,&x);if(!e)e=gps_call(9,&gpsClockId,1,&x);\n if(e)return e>0?-100-e:e;\n'),
    (GPS, ' if(e||(int)x<=0)return e?e:-12;\n gpsClockId=x;', ' if(e||(int)x<=0)return e>0?-100-e:e?e:-12;\n gpsClockId=x;'),
    (GPS, ' e=gps_call(0x1e,give,9,&x);\n return e?e:1;\n}\n', ''' e=gps_call(0x1e,give,9,&x);
 return e>0?-100-e:e?e:1;
}
/* Orbit data (kern.leoxtra). Call 0x1a in the order of xdr_xtra_data_args: 0, client, 0, length, length and bytes, part from 1, parts, 1.
 * That a result of -1 is a refusal is from gps_xtra_inject_xtra_data; what other numbers mean is not known, they count as taken. */
#include "leo_gps.h"
typedef char XTRAFits[(int)LEO_XTRA_PART+32==(int)GPS_ARGS_MAX?1:-1];
static uint8_t *xtraData;static unsigned xtraSize,xtraTurn,xtraParts;static volatile unsigned xtraState;static int xtraError;
static bool xtra_waits(void){return gpsClock>1&&xtraState==(unsigned)LEO_XTRA_WAITS;}
static void gps_give_orbits(GPSRun *run)
{
 uint8_t a[GPS_ARGS_MAX];uint32_t x=0;int e=0;
 if(!xtra_waits())return;
 if(!gpsClockId)run->clock=gps_give_time();                      /* the clock was set after the start of this search */
 IOLockLock(gpsLock);
 const unsigned turn=xtraTurn,parts=(xtraSize+(unsigned)LEO_XTRA_PART-1U)/(unsigned)LEO_XTRA_PART;xtraParts=0;
 IOLockUnlock(gpsLock);
 if(!gpsClockId)e=-12;
 for(unsigned part=1;!e&&part<=parts;part++){
  if(!gps_wanted()||modemStop||!gpsServer)return;               /* not refused: the next search gives it */
  bzero(a,sizeof(a));
  IOLockLock(gpsLock);
  const unsigned at=(part-1U)*(unsigned)LEO_XTRA_PART;
  if(turn!=xtraTurn||at>=xtraSize){IOLockUnlock(gpsLock);return;} /* a newer file came */
  const unsigned n=xtraSize-at<(unsigned)LEO_XTRA_PART?xtraSize-at:(unsigned)LEO_XTRA_PART,room=(n+3U)&~3U;
  memcpy(a+20,xtraData+at,n);
  IOLockUnlock(gpsLock);
  putbe(a+4,gpsClockId);putbe(a+12,n);putbe(a+16,n);
  putbe(a+20U+room,part);putbe(a+24U+room,parts);putbe(a+28U+room,1);
  e=gps_call_bytes(0x1a,a,32U+room,&x);
  if(e>0)e=-100-e;else if(!e&&(int)x==-1)e=-16;
  if(!e)xtraParts=part;
  gps_read();
 }
 if(!gpsServer)return;                                          /* the modem started anew */
 IOLockLock(gpsLock);
 if(turn==xtraTurn){xtraError=e;xtraState=e?(unsigned)LEO_XTRA_REFUSED:(unsigned)LEO_XTRA_TAKEN;}
 IOLockUnlock(gpsLock);
 run->orbits=e?e:1;
 IOLog("leo-gps: orbit data %s, parts %u of %u, error %d\\n",e?"not taken":"taken",xtraParts,parts,e);
}
/* kern.leoxtra (kern_exec.c) */
extern "C" int ios6leo_xtra_set(const unsigned char *data,unsigned size)
{
 if(!gpsLock||gpsClock<2||!leo_xtra_time(data,size))return -1;
 uint8_t *mine=(uint8_t *)IOMalloc(size);if(!mine)return -1;
 memcpy(mine,data,size);
 IOLockLock(gpsLock);
 uint8_t *old=xtraData;const unsigned oldSize=xtraSize;
 xtraData=mine;xtraSize=size;xtraTurn++;xtraParts=0;xtraError=0;xtraState=LEO_XTRA_WAITS;
 IOLockUnlock(gpsLock);
 if(old)IOFree(old,oldSize);
 return 0;
}
extern "C" void ios6leo_xtra_state(struct leo_xtra_state *s)
{
 bzero(s,sizeof(*s));s->version=LEO_XTRA_VERSION;
 if(!gpsLock||gpsClock<2)return;
 s->have=1;
 IOLockLock(gpsLock);
 s->wanted=gpsNode&&!gpsHold&&(gpsNow.state==GPS_SEARCHING||gpsNow.state==GPS_FIX);
 s->state=xtraState;s->size=xtraSize;s->parts=xtraParts;s->error=xtraError;
 IOLockUnlock(gpsLock);
}
'''),
    (GPS, ' if(!e){run->clock=gps_give_time();session=true;e=gps_call(11,get,29,&x);}\n', ''' if(!e){
  run->clock=gps_give_time();gps_give_orbits(run);session=true;
  if(gpsServer)e=gps_call(11,get,29,&x);
  if(!gpsServer){(void)rr_control(RR_HELLO,0,0);e=-14;}         /* the modem started anew meanwhile, as in the loop below */
 }
'''),
    (GPS, '  gps_pump();gps_read();\n  {\n   const uint64_t at=now_ns(),stop=at-turn;turn=at;\n',
     '  gps_pump();gps_read();\n  if(xtra_waits()){gps_give_orbits(run);turn=heard=now_ns();}\n  {\n   const uint64_t at=now_ns(),stop=at-turn;turn=at;\n'),
    (GPS, '  if(!gpsServer){(void)rr_control(RR_HELLO,0,0);e=-14;break;}\n', '''  if(!gpsServer){
   (void)rr_control(RR_HELLO,0,0);e=-14;
   IOLockLock(gpsLock);if(xtraState==(unsigned)LEO_XTRA_TAKEN)xtraState=LEO_XTRA_WAITS;IOLockUnlock(gpsLock); /* it forgot the orbits */
   break;
  }
'''),
    (GPS, '  if(!n)emit("gps: the receiver was not on since the start of the phone\\n");\n', '''  if(!n)emit("gps: the receiver was not on since the start of the phone\\n");
  static const char *const orbits[4]={"none","there, not given yet","taken by the receiver","not taken by the receiver"};
  if(gpsClock>1){snprintf(t,sizeof(t),"gps: orbit data %s, %u bytes, parts %u, error %d\\n",orbits[xtraState&3U],xtraSize,xtraParts,xtraError);emit(t);}
'''),
    (EX, 'SYSCTL_PROC(_kern, OID_AUTO, leogps, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_LOCKED, NULL, 0, sysctl_leogps, "S", "");\n',
     '''SYSCTL_PROC(_kern, OID_AUTO, leogps, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_LOCKED, NULL, 0, sysctl_leogps, "S", "");
/* kern.leoxtra: satellite orbit data for the receiver, brought by /usr/sbin/leo-xtra. Anybody may read the state, only root may write. */
extern int ios6leo_xtra_set(const unsigned char *data, unsigned size);
extern void ios6leo_xtra_state(struct leo_xtra_state *s);
static int
sysctl_leoxtra(__unused struct sysctl_oid *oidp, __unused void *arg1, __unused int arg2, struct sysctl_req *req)
{
	struct leo_xtra_state out;
	int error;

	if (req->newptr != USER_ADDR_NULL) {
		unsigned char *in;
		unsigned size = (unsigned)req->newlen;

		if (!kauth_cred_issuser(kauth_cred_get()))
			return (EPERM);
		if (req->newlen < LEO_XTRA_MIN || req->newlen > LEO_XTRA_MAX)
			return (EINVAL);
		MALLOC(in, unsigned char *, size, M_TEMP, M_WAITOK);
		if (in == NULL)
			return (ENOMEM);
		error = SYSCTL_IN(req, in, size);
		if (!error && ios6leo_xtra_set(in, size))
			error = EINVAL;
		FREE(in, M_TEMP);
		if (error)
			return (error);
	}
	ios6leo_xtra_state(&out);
	return (SYSCTL_OUT(req, &out, sizeof(out)));
}
SYSCTL_PROC(_kern, OID_AUTO, leoxtra, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_LOCKED, NULL, 0, sysctl_leoxtra, "S", "");
'''),
]


def read(p):
    with open(p, 'rb') as f:
        return f.read()


def change(texts, undo=False):
    bad = 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
        t = texts.setdefault(path, read(path))
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and t.count(b)):
            print('NO SINGLE MATCH', os.path.basename(path), t.count(a), repr((new if undo else old)[:90]))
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
    texts = change({}, undo)
    print('all places found;', len(texts), 'files would change')
    if args[:1] == ['out']:
        for p, t in texts.items():
            d = os.path.join(args[1], 'bsd' if '\\bsd\\' in p else 'arm')
            os.makedirs(d, exist_ok=True)
            with open(os.path.join(d, os.path.basename(p)), 'wb') as f:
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
