"""apply.py [write]   on top of cell/safe2. Boot word leo_modem2=2: the six modem steps run by themselves once after the start, then the radio goes on
(never in airplane mode). New: sysctl kern.leocellnets, the list of networks the modem really finds, and choosing one. Nothing of it is stored."""
import os, sys
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
X = W + '/xnu-hd2/xnu/'
A = X + 'iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/'
HEADER = '''/* sysctl kern.leocellnets: look for networks and choose one. Own code. No number of the SIM or the phone in it; `number` is that of the network. */
#ifndef LEO_CELL_NETS_H
#define LEO_CELL_NETS_H
enum { LEO_NETS_VERSION = 1, LEO_NETS_MAX = 12 };
enum { LEO_NETS_NONE, LEO_NETS_SEARCHING, LEO_NETS_DONE, LEO_NETS_FAILED };             /* state */
enum { LEO_PICK_AUTO, LEO_PICK_TRYING, LEO_PICK_OK, LEO_PICK_REFUSED };                 /* pick; REFUSED = back to automatic */
enum { LEO_NET_UNKNOWN, LEO_NET_FREE, LEO_NET_CURRENT, LEO_NET_FORBIDDEN };             /* status */
enum { LEO_NETS_SCAN = 1, LEO_NETS_PICK, LEO_NETS_AUTO, LEO_NETS_FORGET };              /* what; FORGET = the page is left */
struct leo_net { unsigned int status, access; char name[32], number[8]; };              /* access: 0 = GSM, 2 = 3G */
struct leo_cell_nets { unsigned int version, state, round, pick, count, spare[3]; char picked[8]; struct leo_net net[LEO_NETS_MAX]; };
struct leo_cell_nets_order { unsigned int version, what; char number[8]; };             /* number: only with PICK, 5 or 6 digits */
#ifdef KERNEL
#ifdef __cplusplus
extern "C" {
#endif
void ios6leo_cell_nets(struct leo_cell_nets *s);
int ios6leo_cell_nets_order(const struct leo_cell_nets_order *o);
#ifdef __cplusplus
}
#endif
#endif
#endif
'''
NETS = r'''
/* ---- looking for networks ---- */
static struct leo_cell_nets cellNets;static char cellNetsText[1400];
static void cell_nets_scan(void)
{
 const int r=cell_at("AT+COPS=?","+COPS:",cellNetsText,sizeof(cellNetsText),180000);
 struct leo_net found[LEO_NETS_MAX];bzero(found,sizeof(found));unsigned n=0;
 if(r==AT_OK)for(const char *p=cellNetsText;*p&&n<(unsigned)LEO_NETS_MAX;){      /* (status,"long","short","number"[,access]) */
  if(*p++!='(')continue;
  if(*p<'0'||*p>'3'||p[1]!=',')continue;
  struct leo_net e;bzero(&e,sizeof(e));e.status=(unsigned)(*p-'0');p++;
  char part[3][32];bzero(part,sizeof(part));unsigned k=0;
  while(*p==','&&k<3U){
   p++;
   if(*p=='"'){unsigned i=0;for(p++;*p&&*p!='"';p++)if(i<31U&&(unsigned char)*p>=32U)part[k][i++]=*p;if(*p)p++;}
   else while(*p&&*p!=','&&*p!=')')p++;
   k++;
  }
  if(*p==','&&p[1]>='0'&&p[1]<='9')e.access=(unsigned)(p[1]-'0');
  while(*p&&*p!=')')p++;
  unsigned d=0;while(part[2][d]>='0'&&part[2][d]<='9')d++;
  if(k<3U||(d!=5U&&d!=6U)||part[2][d])continue;
  strlcpy(e.number,part[2],sizeof(e.number));strlcpy(e.name,part[0][0]?part[0]:part[1][0]?part[1]:part[2],sizeof(e.name));
  found[n++]=e;
 }
 bzero(cellNetsText,sizeof(cellNetsText));
 IOLockLock(cellLock);
 if(cellNets.state==(unsigned)LEO_NETS_SEARCHING){                /* else the page was left meanwhile */
  if(r==AT_OK){memcpy(cellNets.net,found,sizeof(found));cellNets.count=n;}
  cellNets.state=r==AT_OK?LEO_NETS_DONE:LEO_NETS_FAILED;cellNets.round++;
 }
 IOLockUnlock(cellLock);
 IOLog("leo-cell: search for networks: %u found, %s\n",n,at_why(r));
}
static void cell_nets_pick(const char *number)
{
 char t[40];int r;
 if(number[0]){snprintf(t,sizeof(t),"AT+COPS=1,2,\"%s\"",number);r=cell_at(t,0,0,0,90000);}
 else r=AT_ERROR;
 if(r!=AT_OK)(void)cell_at("AT+COPS=0",0,0,0,60000);              /* never left without a network because one refused */
 IOLockLock(cellLock);
 cellNets.pick=!number[0]?LEO_PICK_AUTO:r==AT_OK?LEO_PICK_OK:LEO_PICK_REFUSED;
 if(r!=AT_OK)bzero(cellNets.picked,sizeof(cellNets.picked));
 IOLockUnlock(cellLock);
}
extern "C" void ios6leo_cell_nets(struct leo_cell_nets *s)
{
 bzero(s,sizeof(*s));s->version=LEO_NETS_VERSION;
 if(cellMode!=2)return;
 IOLockLock(cellLock);*s=cellNets;IOLockUnlock(cellLock);s->version=LEO_NETS_VERSION;
}
extern "C" int ios6leo_cell_nets_order(const struct leo_cell_nets_order *o)
{
 if(cellMode!=2||o->version!=(unsigned)LEO_NETS_VERSION)return -1;
 if(o->what==(unsigned)LEO_NETS_PICK){unsigned d=0;while(d<7U&&o->number[d]>='0'&&o->number[d]<='9')d++;if((d!=5U&&d!=6U)||o->number[d])return -1;}
 int r=0;
 IOLockLock(cellLock);
 if(o->what==(unsigned)LEO_NETS_FORGET){bzero(cellNets.net,sizeof(cellNets.net));cellNets.count=0;cellNets.state=LEO_NETS_NONE;cellNetsScan=false;}
 else if(!dsAllowed||!cellNow.radio_allowed||cellNow.plane||callTalks||cellNow.link==(unsigned)LEO_CELL_LINK_UP)r=-1;
 else if(o->what==(unsigned)LEO_NETS_SCAN){cellNets.state=LEO_NETS_SEARCHING;cellNetsScan=true;}
 else if(o->what==(unsigned)LEO_NETS_PICK){memcpy(cellNets.picked,o->number,sizeof(cellNets.picked));cellNets.pick=LEO_PICK_TRYING;cellNetsPick=true;}
 else if(o->what==(unsigned)LEO_NETS_AUTO){bzero(cellNets.picked,sizeof(cellNets.picked));cellNets.pick=LEO_PICK_TRYING;cellNetsPick=true;}
 else r=-1;
 if(!r)cell_wake_locked();
 IOLockUnlock(cellLock);
 return r;
}

'''
AUTO = r'''
/* ---- leo_modem2=2: by itself after the start ---- */
static bool cell_auto_step(unsigned n)
{
 for(unsigned i=0;i<(n==1U||n==3U?1U:3U);i++){
  if(atStep==99U||modem_reset())return false;
  if(i)IOSleep(3000);
  if(!OSCompareAndSwap(0,1,&modemBusy))return false;              /* somebody types */
  bool ok=false;
  if(OSCompareAndSwap(0,1,&atOwner)){modemEmit=0;modemStop=false;modem_step(n);ok=atStep==n;atOwner=0;}
  modemBusy=0;
  if(ok)return true;
 }
 return false;
}
static void cell_auto_thread(void *,wait_result_t)
{
 /* leo-cell says first whether airplane mode is on. Without a word from it the radio stays off. */
 IOSleep(45000);
 for(unsigned i=0;i<180U&&!cellHeard;i++)IOSleep(1000);
 IOSleep(5000);
 bool ok=cellHeard&&modem_bring_up(true);unsigned n=1;
 stepWatch=3000;
 for(;ok&&n<=6U;n++)if(!cell_auto_step(n)){ok=false;break;}
 stepWatch=60000;
 if(ok&&dsAllowed){
  IOLockLock(cellLock);
  if(!cellWant.every)cellWant.every=30;
  const bool plane=cellNow.plane!=0;if(!plane)cell_order_on();
  cellAutoDone=true;cell_wake_locked();IOLockUnlock(cellLock);
  call_auto_watch();
  IOLog("leo-cell: ready by itself, %s\n",plane?"airplane mode: radio stays off":"radio goes on");
 }else IOLog("leo-cell: automatic start ended before step %u, heard=%u, reset=%u\n",n,(unsigned)cellHeard,(unsigned)modem_reset());
 thread_terminate_self();
}
'''
C, M, L, K = A + 'IOS6LeoCell.h', A + 'IOS6LeoModem.h', A + 'IOS6LeoCall.h', X + 'bsd/kern/kern_exec.c'
P = {
 M: [
  ('stepsOn=at==1;', 'stepsOn=at==1||at==2;autoOn=at==2;'),
  ('static bool stepsOn;', 'static bool stepsOn,autoOn;static volatile unsigned stepWatch=60000; /* ms of watching after a step */\nstatic '
   'bool stepsPad;'),
  ('now_ns()-start<60000ULL*MS){\n  gps_pump();trace_look(false);', 'now_ns()-start<(uint64_t)stepWatch*MS){\n  gps_pump();trace_look(false);'),
 ],
 C: [
  ('static uint64_t cellAskNext,', 'static bool cellNetsScan,cellNetsPick,cellAutoDone;static volatile bool cellHeard;static void call_auto_watch(void);static void cell_order_on(void);\nstatic uint64_t cellAskNext,'),
  (' char line[160];uint8_t text[40+LEO_CELL_APN_MAX+8];', ' static char line[1400];                                        /* the owner of the channel only; a list of networks is long */\n uint8_t text[40+LEO_CELL_APN_MAX+8];'),
  ('static unsigned cell_step(void)\n{\n', NETS.lstrip('\n') + 'static unsigned cell_step(void)\n{\n if(!dsAllowed)return CELL_FOREVER;                              /* orders wait until the lock is open; opening wakes this thread */\n'),
  (' cellWant.off=cellWant.on=cellWant.ask=cellWant.emit=cellWant.test=false;\n',
   ' cellWant.off=cellWant.on=cellWant.ask=cellWant.emit=cellWant.test=false;\n const bool scan=cellNetsScan&&!off&&!on,pick=cellNetsPick&&!off&&!on;if(scan)cellNetsScan=false;if(pick)cellNetsPick=false;\n'
   ' char number[8];memcpy(number,cellNets.picked,sizeof(number));number[7]=0;\n'),
  (' if((off||on||ask||due||dial||test)&&cell_at_take()){\n', ' if((off||on||ask||due||dial||test||scan||pick)&&cell_at_take()){\n'),
  ('  if(on)cell_radio_on();\n', '  if(on)cell_radio_on();\n  if((scan||pick)&&cell_ground()){if(pick)cell_nets_pick(number);if(scan)cell_nets_scan();cellAnsweredAt=0;}\n'),
  (' if(cellWant.ask||cellWant.emit||', ' if(cellNetsScan||cellNetsPick||cellWant.ask||cellWant.emit||'),
  ('static void cell_register(void)\n', AUTO.lstrip('\n') + 'static void cell_register(void)\n'),
  (' else{cellMode=0;IOLog("leo-cell: no thread\\n");}\n', ' else{cellMode=0;IOLog("leo-cell: no thread\\n");return;}\n t=THREAD_NULL;\n'
   ' if(autoOn&&mode==2&&kernel_thread_start_priority(cell_auto_thread,0,IOS6_LEO_BACKGROUND_THREAD_PRIORITY,&t)==KERN_SUCCESS)thread_deallocate(t);\n'),
  (' if(!cellMode||!dsAllowed)return;                                  /* locked: no rows in Settings, leo-cell ends */',
   ' if(!cellMode||(!dsAllowed&&!autoOn))return;                       /* locked: no rows in Settings, leo-cell ends */'),
  (' if(!cellMode||!dsAllowed||s->version!=(unsigned)LEO_CELL_VERSION)return -1; /* locked: no order waits for step 6 */',
   ' if(!cellMode||(!dsAllowed&&!autoOn)||s->version!=(unsigned)LEO_CELL_VERSION)return -1; /* with leo_modem2=2 an order waits for step 6 */'),
  ('   if(!typed)cellNow.plane=v;\n', '   const bool was=cellNow.plane!=0;if(!typed)cellNow.plane=v;\n   if(!v&&was&&!typed&&cellAutoDone)cell_order_on();              /* the plane is gone: like at the start */\n'),
  (' if(!r)cell_wake_locked();\n IOLockUnlock(cellLock);\n return r;\n}\nextern "C" int ios6leo_cell_set(const struct leo_cell_set *s){return cell_set(s,false);}',
   ' if(!r)cell_wake_locked();\n IOLockUnlock(cellLock);\n if(!r&&!typed)cellHeard=true;\n return r;\n}\nextern "C" int ios6leo_cell_set(const struct leo_cell_set *s){return cell_set(s,false);}'),
 ],
 L: [
  ('extern "C" int ios6leo_call_set(', '''/* the phone rings only when somebody watches; leo-phone asked for it while the lock was still shut */
static void call_auto_watch(void)
{
 struct leo_call_set s;if(!callM)return;
 bzero(&s,sizeof(s));s.version=LEO_CALL_VERSION;s.key=LEO_CALL_WATCH;s.value=1;(void)leo_calls_set(callM,&s);bzero(&s,sizeof(s));
}
extern "C" int ios6leo_call_set('''),
 ],
 K: [
  ('SYSCTL_PROC(_kern, OID_AUTO, leocell, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_ANYBODY | CTLFLAG_LOCKED, NULL, 0, sysctl_leocell, "S", "");\n',
   '''SYSCTL_PROC(_kern, OID_AUTO, leocell, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_ANYBODY | CTLFLAG_LOCKED, NULL, 0, sysctl_leocell, "S", "");
/* kern.leocellnets: the networks found by a search, and choosing one. Orders only from the page in Settings or root. */
#include "leo_cell_nets.h"
static int
sysctl_leocellnets(__unused struct sysctl_oid *oidp, __unused void *arg1, __unused int arg2, struct sysctl_req *req)
{
	struct leo_cell_nets *out;
	int error;

	if (req->newptr != USER_ADDR_NULL) {
		struct leo_cell_nets_order in;

		if (!kauth_cred_issuser(kauth_cred_get()) && !leo_cell_is_page(current_proc()))
			return (EPERM);
		if (req->newlen != sizeof(in))
			return (EINVAL);
		error = SYSCTL_IN(req, &in, sizeof(in));
		if (error)
			return (error);
		if (ios6leo_cell_nets_order(&in))
			return (EBUSY);
	}
	MALLOC(out, struct leo_cell_nets *, sizeof(*out), M_TEMP, M_WAITOK | M_ZERO);
	if (out == NULL)
		return (ENOMEM);
	ios6leo_cell_nets(out);
	error = SYSCTL_OUT(req, out, sizeof(*out));
	FREE(out, M_TEMP);
	return (error);
}
SYSCTL_PROC(_kern, OID_AUTO, leocellnets, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_ANYBODY | CTLFLAG_LOCKED, NULL, 0, sysctl_leocellnets, "S", "");
'''),
 ],
}
out, bad = {}, 0
for f, l in P.items():
    b = open(f, encoding='latin1', newline='').read(); crlf = '\r\n' in b; t = b.replace('\r\n', '\n')
    for a, n in l:
        if t.count(a) != 1: print(os.path.basename(f), 'found', t.count(a), 'times:', a[:90].replace('\n', '|')); bad = 1
        t = t.replace(a, n, 1)
    if f == M: t = t.replace('\nstatic bool stepsPad;static volatile bool dsAllowed;', '\nstatic volatile bool dsAllowed;')
    if f == C and '#include "leo_cell_nets.h"' not in t:
        i = t.index('#include "leo_cell_abi.h"'); t = t[:i] + '#include "leo_cell_nets.h"\n' + t[i:]
    out[f] = t.replace('\n', '\r\n') if crlf else t
if bad: sys.exit(1)
if 'write' in sys.argv:
    for f, t in out.items(): open(f, 'w', encoding='latin1', newline='').write(t)
    for d in (A, X + 'bsd/kern/', W + '/cell/auto/'): open(d + 'leo_cell_nets.h', 'w', newline='\n').write(HEADER)
    print('WRITTEN')
else: print('all places found')
