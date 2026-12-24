"""apply_check.py [write [my-lock] | undo [my-lock] | out DIR]   sysctl kern.leocheck: reading for the page "Hardware Check", four tests
with a time limit, "Faster Touch", and a counter of SpringBoard's crashes.
For the first kernel AFTER B11. Goes on a tree that has kern.leogps (B10 and later) and the light patch (leo_light_look.h, applied BEFORE this
one). Without a word: check only. Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours. Undo puts exactly the old text back.
Anybody may read, only root may write one key of a fixed list. Nothing runs by itself; the radio is only asked, never switched.
Without a write from leo-wifi-dhcp only counters are new: key presses, failed card reads, SpringBoard's end."""
import os
import sys

K = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(os.path.dirname(K)))
X = W + r'\xnu-hd2\xnu'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
B = X + r'\bsd\kern' + '\\'
AUDIO, MODEM, ALERTS, BT, CARD, TOUCH = (A + n for n in ('IOS6LeoAudio.cpp', 'IOS6LeoModem.h', 'IOS6LeoAlerts.cpp', 'IOS6LeoBluetooth.cpp',
                                                       'IOS7LeoSDCC2.cpp', 'IOS7LeoHIDTouch.cpp'))
EX, HEAD, LIGHT = B + 'kern_exec.c', K + r'\leo_check.h', A + 'leo_light_look.h'
NEW = [(A + 'leo_check.h', HEAD), (B + 'leo_check.h', HEAD), (B + 'leo_light_look.h', LIGHT)]

AUDIO_LAST = 'extern "C" void ios6leo_audio_last(uint32_t words[8])\n'
MODEM_THREAD = 'static void modem_thread(void *,wait_result_t)\n{\n'
MODEM_COMMAND = '/* modem = SIM, signal, operator | modem ch | modem gps [SECONDS] | modem stop */\n'
ALERTS_KEYVIB = '#include "IOS6LeoKeyVib.h"\n'
BT_REGISTER = 'extern const IORegistryPlane *gIODTPlane;\nextern "C" void ios6leo_register_bluetooth(IOService *platform){\n'
CARD_NOTE = ' note();ioStats.sd_requests++;ioStats.sd_sectors+=completed/512U;'
CARD_STATS = 'static struct ios7leo_io_stats ioStats;\n'
CARD_SAVE = '/* HD2SAVE.BIN for sysctl kern.leosave (bsd/kern/kern_exec.c): 0 open, 1 read, 2 write. */\n'
TOUCH_WATCH = 'static int leoTouchMulti=-1,leoTouchWatch=-1;\n'
TOUCH_TICK = '  if(leoTouchWatch && service->watch(source))return;\n'
TOUCH_KEYS = '  if(mask&~oldKeys)++leoInputCount;\n'
TOUCH_COUNTS = 'extern "C" void ios6leo_winkey_counts(unsigned *presses,unsigned *holds){*presses=leoWinPresses;*holds=leoWinHolds;}\n'
EX_EXIT = 'static void\nleo_search_exit(pid_t pid, int status)\n{\n'
EX_CALL = '\tleo_search_exit(pid, status);\n\tif (leo_back_key != 1 && !leo_back_quiet)\n'
EX_GATE = '\tOSIncrementAtomic((volatile SInt32 *)&leo_save_starts);\n'
EX_LAST = 'SYSCTL_PROC(_kern, OID_AUTO, leogps, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_LOCKED, NULL, 0, sysctl_leogps, "S", "");\n'

EDITS = [
    # sound: the headphone contact and a tone from the earpiece
    (AUDIO, 'static bool jack_in(void)\n{\n static int mode=-1;\n', '''static int jackMode=-1;                                            /* leo_jack once it was read; 1 = the contact counts */
static bool jack_in(void)
{
 int &mode=jackMode;
'''),
    (AUDIO, AUDIO_LAST, '''/* ---- sysctl kern.leocheck (kern_exec.c) ---- */
#include "leo_check.h"
static volatile UInt32 checkEar;static volatile int checkEarResult=-1;  /* LEO_RUN_... */
static void check_ear_thread(void *,wait_result_t)
{
 const int r=ios6leo_audio_ear(LEO_C_EAR_HZ,LEO_C_EAR_MS);
 checkEarResult=r;OSMemoryBarrier();checkEar=r?(UInt32)LEO_RUN_FAILED:(UInt32)LEO_RUN_DONE;
 thread_terminate_self();
}
extern "C" int ios6leo_check_ear(void)
{
 const UInt32 was=checkEar;
 if(!engRegistered||was==(UInt32)LEO_RUN_NOW||!OSCompareAndSwap(was,(UInt32)LEO_RUN_NOW,&checkEar))return -1;
 checkEarResult=-1;
 thread_t t=THREAD_NULL;
 if(kernel_thread_start_priority(check_ear_thread,0,31,&t)==KERN_SUCCESS){thread_deallocate(t);return 0;}
 checkEar=(UInt32)LEO_RUN_FAILED;return -1;
}
/* The pin gets its pull-up at the first sound. This does the same without a sound. */
extern "C" int ios6leo_check_jack(void)
{
 if(!engRegistered||!audioLock)return -1;
 if(jackMode>=0)return 0;
 if(!IOLockTryLock(audioLock))return -1;
 (void)jack_in();
 IOLockUnlock(audioLock);return 0;
}
extern "C" void ios6leo_check_audio(struct leo_check_state *s)
{
 if(!engRegistered)return;
 s->have|=1U<<LEO_CH_AUDIO|(micMode>1U?1U<<LEO_CH_MIC:0U);
 if(jackMode==1&&gpio1)s->jack=gpio1[0x864/4]&(1U<<(145U-122U))?(unsigned)LEO_JACK_OUT:(unsigned)LEO_JACK_IN;
 s->ear=checkEar;OSMemoryBarrier();
 if(s->ear==(unsigned)LEO_RUN_DONE||s->ear==(unsigned)LEO_RUN_FAILED)s->ear_result=checkEarResult;
}
''' + AUDIO_LAST),

    # modem: two of the questions of `modem`, silent
    (MODEM, MODEM_THREAD, '''/* sysctl kern.leocheck: is the radio on, how strong is the signal. Only the two questions, no setting, no text kept. */
#include "leo_check.h"
static volatile unsigned askState,askRadio;static volatile int askSignal;static volatile uint64_t askAt;
static void modem_ask(void)
{
 char t[80];const char *p;int r=AT_TIMEOUT;unsigned v;
 for(unsigned i=0;i<3&&r==AT_TIMEOUT&&!modemStop;i++)r=at_query("AT","+",t,sizeof(t),1500);
 if(r!=AT_OK)return;
 r=at_query("AT+CFUN?","+CFUN:",t,sizeof(t),5000);p=t;
 if(r!=AT_OK||*p<'0'||*p>'9')return;
 v=number(&p);askRadio=v==1U?(unsigned)LEO_RADIO_ON:v==0U||v==4U?(unsigned)LEO_RADIO_OFF:(unsigned)LEO_RADIO_UNKNOWN;
 askSignal=0;
 if(askRadio==(unsigned)LEO_RADIO_ON){
  r=at_query("AT+CSQ","+CSQ:",t,sizeof(t),5000);p=t;
  if(r==AT_OK&&*p>='0'&&*p<='9'){v=number(&p);if(v<=31U)askSignal=-113+2*(int)v;}
 }
 askAt=now_ns();OSMemoryBarrier();askState=LEO_RUN_DONE;
}
''' + MODEM_THREAD),
    (MODEM, '  else{IOSleep(50);modem_network();}\n }\n modem_say("hd2> ");\n modemBusy=0;\n',
     '  else{IOSleep(50);if(modemWhat==3U)modem_ask();else modem_network();}\n }\n'
     ' if(modemWhat==3U&&askState!=(unsigned)LEO_RUN_DONE){askRadio=LEO_RADIO_UNKNOWN;askSignal=0;askAt=0;askState=LEO_RUN_FAILED;}\n'
     ' if(modemWhat!=3U)modem_say("hd2> ");\n modemBusy=0;\n'),
    (MODEM, MODEM_COMMAND, '''extern "C" int ios6leo_check_radio(void)
{
 if(!rpcLock||!modemOn||!OSCompareAndSwap(0,1,&modemBusy))return -1;
 modemEmit=0;modemWhat=3U;modemStop=false;askState=LEO_RUN_NOW;
 thread_t t=THREAD_NULL;
 if(kernel_thread_start_priority(modem_thread,0,IOS6_LEO_BACKGROUND_THREAD_PRIORITY,&t)==KERN_SUCCESS){thread_deallocate(t);return 0;}
 askState=LEO_RUN_FAILED;modemBusy=0;return -1;
}
extern "C" void ios6leo_check_modem(struct leo_check_state *s)
{
 if(!rpcLock||!modemOn)return;
 s->have|=1U<<LEO_CH_RADIO;s->radio_ask=askState;OSMemoryBarrier();
 if(s->radio_ask!=(unsigned)LEO_RUN_DONE)return;
 const uint64_t at=askAt,now=now_ns();
 s->radio=askRadio;s->signal=askSignal;s->radio_age=now>at?(int)((now-at)/(1000ULL*MS)):0;
}
''' + MODEM_COMMAND),

    # notification light
    (ALERTS, ALERTS_KEYVIB, '''/* sysctl kern.leocheck: 1 green, 2 amber, 3 blink for a few seconds, 0 = back to automatic. The tick of the next second writes it. */
#include "leo_check.h"
extern "C" int ios6leo_check_led(unsigned mode)
{
 if(ledBoot<=0||mode>3U)return -1;
 if(!mode){ledManual=LED_NONE;return 0;}
 ledManualUntil=nowNs()+(uint64_t)LEO_C_LED_SECONDS*1000000000ULL;OSMemoryBarrier();ledManual=mode;return 0;
}
extern "C" void ios6leo_check_alerts(struct leo_check_state *s)
{
 if(ledBoot<=0)return;
 const unsigned shown=ledApplied;
 s->have|=1U<<LEO_CH_LED;s->led=shown<4U?shown+1U:0U;s->led_errors=ledErrors;
}

''' + ALERTS_KEYVIB),

    # Bluetooth chip: no address, no name
    (BT, BT_REGISTER, '''/* sysctl kern.leocheck */
#include "leo_check.h"
extern "C" void ios6leo_check_bt(struct leo_check_state *s){
 if(!btLock)return;
 s->have|=btReady?1U<<LEO_CH_BT:0U;s->bt_power=btPower?1U:0U;s->bt_patch=btPatch==1?(unsigned)LEO_BT_PATCH_LOADED:btPatch==2?(unsigned)LEO_BT_PATCH_FAILED:(unsigned)LEO_BT_PATCH_NOT_YET;
 s->bt_rx=(unsigned)btStatRx;s->bt_tx=(unsigned)btStatTx;
}

''' + BT_REGISTER),

    # memory card
    (CARD, CARD_STATS, CARD_STATS + 'static uint32_t sdFailed;                                          /* requests that ended with an error; under its mutex too */\n'),
    (CARD, CARD_NOTE, ' note();if(result!=kIOReturnSuccess)++sdFailed;ioStats.sd_requests++;ioStats.sd_sectors+=completed/512U;'),
    (CARD, CARD_SAVE, '''/* sysctl kern.leocheck: looks without the lock */
#include "leo_check.h"
extern "C" void ios6leo_check_card(struct leo_check_state *s)
{
 uint32_t speed[8];
 if(!slotDevice)return;
 for(unsigned i=0;i<8U;i++)speed[i]=0;
 ios6leo_sd_speed(speed);
 s->have|=1U<<LEO_CH_CARD;s->card_reads=(unsigned)ioStats.sd_requests;s->card_failed=sdFailed;
 s->card_restarts=ioStats.sd_restarts;s->card_stopped=speed[6]>>3&1U;
}
''' + CARD_SAVE),

    # keys, and the touch line
    (TOUCH, TOUCH_WATCH, TOUCH_WATCH + '''static volatile int leoTouchWish=-1;                               /* kern.leocheck: 0 or LEO_C_TOUCH_MS, taken over by the panel's own tick */
static volatile uint32_t leoKeyPresses[8];                         /* the bits of LeoButtonsState.stable */
'''),
    (TOUCH, TOUCH_TICK, '  if(leoTouchWish>=0)leoTouchWatch=leoTouchWish;                   /* only here, so one pass never sees two values */\n' + TOUCH_TICK),
    (TOUCH, TOUCH_KEYS, TOUCH_KEYS + '  for(unsigned i=0;i<8U;i++)if((mask&~oldKeys)>>i&1U)++leoKeyPresses[i];\n'),
    (TOUCH, TOUCH_COUNTS, TOUCH_COUNTS + '''/* sysctl kern.leocheck */
#include "leo_check.h"
typedef char LeoCheckSameKeys[sizeof(leoKeyPresses)/sizeof(leoKeyPresses[0])==(unsigned)LEO_KEY_COUNT?1:-1];
extern "C" int ios6leo_check_touch(unsigned on)
{
 if(!leoAuxBusOwner||on>1U)return -1;
 leoTouchWish=on?(int)LEO_C_TOUCH_MS:0;return 0;
}
extern "C" void ios6leo_check_input(struct leo_check_state *s)
{
 const int wish=leoTouchWish;
 s->have|=1U<<LEO_CH_KEYS|(leoAuxBusOwner?1U<<LEO_CH_TOUCH:0U);
 s->touch=(wish>=0?wish:leoTouchWatch)>0?1U:0U;
 for(unsigned i=0;i<(unsigned)LEO_KEY_COUNT;i++)s->keys[i]=leoKeyPresses[i];
}
'''),

    # how SpringBoard ended
    (EX, EX_EXIT, '''/* kern.leocheck: SpringBoard, with or without our library. Its own end and signal 15 (GPU switch, restart, power-off) are planned. */
static volatile pid_t leo_board_pid;
static volatile unsigned leo_board_crashes;
static void
leo_board_exit(pid_t pid, int status)
{
	if (!pid || pid != leo_board_pid)
		return;
	leo_board_pid = 0;
	if (status != 0 && !(WIFSIGNALED(status) && WTERMSIG(status) == SIGTERM))
		++leo_board_crashes;
}

''' + EX_EXIT),
    (EX, EX_CALL, '\tleo_board_exit(pid, status);\n' + EX_CALL),
    (EX, EX_GATE, EX_GATE + '\tleo_board_pid = p->p_pid;\n'),
    (EX, EX_LAST, EX_LAST + '''/*
 * kern.leocheck: the page "Hardware Check" (leo_check.h). Anybody may read. Only root may write, one key from a fixed list;
 * each action has its limit in the driver and ends by itself.
 */
#include "leo_check.h"
extern int ios6leo_check_ear(void), ios6leo_check_jack(void), ios6leo_check_radio(void);
extern int ios6leo_check_led(unsigned mode), ios6leo_check_touch(unsigned on);
extern void ios6leo_check_audio(struct leo_check_state *s), ios6leo_check_modem(struct leo_check_state *s);
extern void ios6leo_check_alerts(struct leo_check_state *s), ios6leo_check_bt(struct leo_check_state *s);
extern void ios6leo_check_card(struct leo_check_state *s), ios6leo_check_input(struct leo_check_state *s);
static volatile unsigned leo_check_note;
static int
leo_check_do(const struct leo_check_set *in)
{
	unsigned i, bad = 0;

	switch (in->key) {
	case LEO_C_SENSORS:
		if (in->value > 3)
			return (-1);
		for (i = 0; i < 2; i++)
			if (ios6leo_light_probe(i, (in->value >> i & 1) ? LEO_C_SENSOR_SECONDS : 0) && (in->value >> i & 1))
				bad = 1;
		return (bad ? -1 : 0);
	case LEO_C_JACK:
		return (in->value == 1 ? ios6leo_check_jack() : -1);
	case LEO_C_EAR:
		return (in->value == 1 ? ios6leo_check_ear() : -1);
	case LEO_C_LED:
		return (ios6leo_check_led(in->value));
	case LEO_C_RADIO:
		return (in->value == 1 ? ios6leo_check_radio() : -1);
	case LEO_C_TOUCH:
		return (ios6leo_check_touch(in->value));
	case LEO_C_NOTE:
		leo_check_note = in->value;
		return (0);
	}
	return (-1);
}
static int
sysctl_leocheck(__unused struct sysctl_oid *oidp, __unused void *arg1, __unused int arg2, struct sysctl_req *req)
{
	struct leo_check_state out;
	unsigned i;
	int error;

	if (req->newptr != USER_ADDR_NULL) {
		struct leo_check_set in;

		if (!kauth_cred_issuser(kauth_cred_get()))
			return (EPERM);
		if (req->newlen != sizeof(in))
			return (EINVAL);
		error = SYSCTL_IN(req, &in, sizeof(in));
		if (error)
			return (error);
		if (in.version != LEO_CHECK_VERSION || leo_check_do(&in))
			return (EINVAL);
	}
	bzero(&out, sizeof(out));
	out.version = LEO_CHECK_VERSION;
	out.ear_result = out.radio_age = -1;
	for (i = 0; i < 2; i++)
		ios6leo_light_look(i, &out.sensor[i]);
	ios6leo_check_audio(&out);
	ios6leo_check_modem(&out);
	ios6leo_check_alerts(&out);
	ios6leo_check_bt(&out);
	ios6leo_check_card(&out);
	ios6leo_check_input(&out);
	out.board_starts = leo_save_starts;
	out.board_crashes = leo_board_crashes;
	out.note = leo_check_note;
	return (SYSCTL_OUT(req, &out, sizeof(out)));
}
SYSCTL_PROC(_kern, OID_AUTO, leocheck, CTLTYPE_OPAQUE | CTLFLAG_RW | CTLFLAG_LOCKED, NULL, 0, sysctl_leocheck, "S", "");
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
    if any(os.path.exists(n) != undo for n, _ in NEW):
        sys.exit('NOTHING WRITTEN: leo_check.h or bsd\\kern\\leo_light_look.h is ' + ('not ' if undo else 'already ') + 'in the tree')
    texts = build(undo)
    print('all places found;', len(texts) + len(NEW), 'files would change')
    if not undo and not os.path.exists(LIGHT):
        print('BUT leo_light_look.h is not in the tree: the light patch has to be applied first')
        if args[:1] == ['write']:
            sys.exit('NOTHING WRITTEN')
    if args[:1] == ['out']:
        os.makedirs(args[1], exist_ok=True)
        for p, t in [*texts.items(), (HEAD, read(HEAD))]:
            with open(os.path.join(args[1], os.path.basename(p)), 'wb') as f:
                f.write(t)
    elif args[:1] == ['write'] or undo:
        if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
            sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
        for p, t in [*texts.items(), *([] if undo else [(n, read(h)) for n, h in NEW])]:
            with open(p, 'wb') as f:
                f.write(t)
        for n, _ in NEW if undo else ():
            os.remove(n)
        print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main()
