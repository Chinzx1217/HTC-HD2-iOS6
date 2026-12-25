r"""apply.py [write|undo|out DIR]   the AT channel DS after the two RESETs of 25 Dec: one small step at a time, watched, and the modem's own crash text.
On top of the tree of 25 Dec 18:38 (radio\apply.py and the lock dsAllowed / `modem yes`). Changes IOS6LeoModem.h and IOS6LeoCell.h."""
import os
import sys
HERE = os.path.dirname(os.path.abspath(__file__))
X = os.path.normpath(os.path.join(HERE, '..', '..', 'xnu-hd2', 'xnu'))
A = os.path.join(X, 'iokit', 'Drivers', 'KernelBuiltIn', 'ARM', 'AppleARMPlatform')

LOCK_OLD = '''/* The modem fell into reset seconds after the first opening of its AT channel, twice on the phone, and Wi-Fi, Bluetooth, sound and GPS with it.
 * Until that is explained nothing opens the channel before `modem yes` was typed in this start. */
static volatile bool dsAllowed;
'''
LOCK_NEW = r'''/* `modem step N`. Each step only after the one before it passed in this start; 3 may be left out. A step passes when the modem answered and
 * stayed out of RESET for a minute. All six passed = the lock is open for this start. */
static unsigned atStep; /* the last one that passed; 99 = the modem fell into RESET */
static void modem_step(unsigned n)
{
 static const char *const command[7]={0,0,"AT","AT@BRIC=0","AT+CFUN=0","AT+CFUN?","AT+CPIN?"};
 char t[80];int r=AT_OK;const uint64_t start=now_ns();t[0]=0;
 modem_say("step %u: %s, then one minute of watching\n",n,n==1U?"the AT channel is opened, nothing is sent":command[n]);
 if(n==1U){if(!chan_open(&chAt,"DS",0,2000)){modem_say("step 1: DS did not open%s\n",modem_reset()?", the modem is in RESET":"");return;}}
 else if(!chAt.ready||!chan_is_open(&chAt)){modem_say("step %u: the AT channel is closed\n",n);return;}
 else{
  r=at_query(command[n],n==5U?"+CFUN:":n==6U?"+CPIN:":"+",t,sizeof(t),8000);
  modem_say(" %u ms: %s%s\n",(unsigned)((now_ns()-start)/MS),r==AT_OK?"OK ":at_why(r),r==AT_OK&&n>=5U?t:"");
  for(unsigned i=0;i<sizeof(t);i++)t[i]=0;
 }
 while(!modemStop&&!modem_reset()&&now_ns()-start<60000ULL*MS){
  gps_pump();
  while(chan_pump(&chAt)||chAt.accLen){for(uint32_t i=0;i<chAt.accLen;i++)chAt.acc[i]=0;chAt.accLen=0;}
  IOSleep(50);
 }
 if(modem_reset()){
  atStep=99;modem_say("step %u: RESET, %u ms after the start of the step. What the modem says:\n",n,(unsigned)((now_ns()-start)/MS));
  IOSleep(500);modem_why();return;
 }
 if(modemStop||r==AT_TIMEOUT||r==AT_CHANNEL||!chan_is_open(&chAt)){modem_say("step %u: not passed (%s), no RESET so far\n",n,modemStop?"stopped":"no answer");return;}
 atStep=n;if(n==6U)dsAllowed=true;
 modem_say("step %u: PASSED, no RESET\n",n);
}
'''
QUERY_OLD = 'static int at_query(const char *command,const char *want,char *out,unsigned cap,unsigned timeoutMs)\n{\n'
OPEN_NEW = r'''/* The AT channel for `modem` and `cell`. With leo_at=2 or 3 the first use in a start sends what HTC-side Linux sends first after a start from MAGLDR
 * (tytung smd_tty.c, "sent missing AT commands to fix RIL on NAND boot"): AT@BRIC=0, and with 3 also AT+CFUN=0. No answer = no channel. */
static bool at_open(void)
{
 static bool done;char t[40];int r=AT_TIMEOUT;
 if(modem_reset()||!chan_open(&chAt,"DS",0,2000))return false;
 if(atMode<2||done)return true;
 IOSleep(50);
 for(unsigned i=0;i<3U&&r==AT_TIMEOUT;i++)r=at_query("AT","+",t,sizeof(t),1500);
 if(r!=AT_OK)return false;
 r=at_query("AT@BRIC=0","+",t,sizeof(t),5000);if(r==AT_TIMEOUT||r==AT_CHANNEL)return false;
 if(atMode==3){r=at_query("AT+CFUN=0","+",t,sizeof(t),15000);if(r==AT_TIMEOUT||r==AT_CHANNEL)return false;}
 return done=true;
}
'''
RESET_NEW = r'''/* ---- the modem's RESET and its own words about it ---- */
static bool modem_reset(void){uint32_t n=0,s=smem?smem_item(SMEM_SMSM_STATE,&n):0;return s&&n>=12U&&(sr32(s+4)&SMSM_RESET);}
/* Printable text of one shared memory item, read only. Digit runs of 8 or more are starred before the text is cut into lines. */
static void why_text(const char *label,uint32_t id,uint32_t cap)
{
 uint32_t n=0,o=smem_item(id,&n),run=0;char line[91];unsigned k=0;bool any=false;
 if(!o||!n){modem_say(" %s: not there\n",label);return;}
 modem_say(" %s, %u bytes:\n",label,n);
 for(uint32_t i=0;i<n&&i<cap;i++){
  char c=(char)sr8(o+i);const bool digit=c>='0'&&c<='9';
  if(!digit)run=0;
  else{if(!run)while(i+run<n&&sr8(o+i+run)>='0'&&sr8(o+i+run)<='9')run++;if(run>=8U)c='*';}
  const bool text=c>=' '&&c<127;
  if(text){any=true;line[k++]=c;}else if(k&&line[k-1U]!='|')line[k++]='|';
  if(k&&(c=='\n'||k==sizeof(line)-1U)){line[k]=0;modem_say("  %s\n",line);k=0;}
 }
 line[k]=0;if(k&&any)modem_say("  %s\n",line);
 if(!any)modem_say("  no text\n");
}
static void modem_why(void)
{
 uint32_t n=0,s=smem_item(SMEM_SMSM_STATE,&n);
 if(s&&n>=12U)modem_say("smsm apps=%x modem=%x dsp=%x: %s\n",sr32(s),sr32(s+4),sr32(s+8),modem_reset()?"the modem is in RESET":"no RESET");
 why_text("error message (item 6)",6,200);why_text("crash log (item 408)",408,1200);
}

'''
MODEM = [
    ('static unsigned atUnsolicited;static int atCme;\n',
     'static unsigned atUnsolicited;static int atCme;\n'
     '/* The modem fell into RESET right after the first use of its AT channel, twice on the phone, and Wi-Fi, Bluetooth, sound and GPS with it.\n'
     ' * Boot argument leo_at: 0 or missing = the channel stays shut until `modem step 1` to 6 have passed in this start; 1 = open; 2, 3 = see at_open(). */\n'
     'static int atMode;static volatile bool dsAllowed;\n'),
    (' int enabled=0;(void)PE_parse_boot_argn("leo_modem",&enabled,sizeof(enabled));\n',
     ' int enabled=0;(void)PE_parse_boot_argn("leo_modem",&enabled,sizeof(enabled));\n'
     ' int at=0;(void)PE_parse_boot_argn("leo_at",&at,sizeof(at));if(at>=1&&at<=3){atMode=at;dsAllowed=true;}\n'),
    ('/* ---- AT queries ---- */\n', RESET_NEW + '/* ---- AT queries ---- */\n'),
    (QUERY_OLD + ' char line[160];unsigned n=0,len=0;uint8_t text[32];\n out[0]=0;atCme=-1;\n',
     QUERY_OLD + ' char line[160];unsigned n=0,len=0;uint8_t text[32];\n out[0]=0;atCme=-1;if(modem_reset())return AT_CHANNEL;\n'),
    ('  if(modemStop||now_ns()-start>=(uint64_t)timeoutMs*MS)break;\n  if(!chan_pump(&chAt)&&!chan_is_open(&chAt)){result=AT_CHANNEL;break;}\n',
     '  if((modemStop&&modemBusy)||now_ns()-start>=(uint64_t)timeoutMs*MS)break;\n  if((!chan_pump(&chAt)&&!chan_is_open(&chAt))||modem_reset()){result=AT_CHANNEL;break;}\n'),
    (' if(r==AT_CHANNEL)return "channel closed";\n', ' if(r==AT_CHANNEL)return modem_reset()?"the modem is in RESET":"channel closed";\n'),
    ('static void modem_registration(const char *label', OPEN_NEW + 'static void modem_registration(const char *label'),
    (LOCK_OLD, LOCK_NEW),
    ('  if(ok)modem_channels();else modem_say("modem: shared memory not mapped, try again\\n");\n }else if(modem_bring_up(modemWhat==2U)){\n',
     '  if(!ok)modem_say("modem: shared memory not mapped, try again\\n");else if(modemSeconds)modem_why();else modem_channels();\n }else if(modem_bring_up(modemWhat==2U||modemWhat==4U)){\n'),
    ('   if(!chan_open(&chAt,"DS",0,2000))modem_say("modem: AT channel DS did not open (see: modem ch)\\n");\n',
     '   if(modemWhat==4U)modem_step(modemSeconds);\n   else if(!at_open())modem_say("modem: AT channel DS did not open or did not answer (see: modem why)\\n");\n'),
    ('/* modem yes = SIM, signal, operator | modem ch |', '/* modem step N, modem why: see modem_step(), modem_why() | modem yes = SIM, signal, operator | modem ch |'),
    (' if(!*rest){modem_say("modem: NOT asked. This question has put the modem into reset twice; Wi-Fi, Bluetooth, sound and GPS then fail until the phone is switched off and on. To do it all the same: modem yes\\n");return;}\n',
     ' if(!*rest||(!strncmp(rest,"yes",4)&&!dsAllowed)){modem_say("modem: NOT asked. This question has put the modem into reset twice; Wi-Fi, Bluetooth, sound and GPS then fail until the phone is switched off and on.\\n");\n'
     '  modem_say(dsAllowed?"To ask: modem yes\\n":"Locked. First `modem why`, then one at a time `modem step 1` to `modem step 6`; stop at the first RESET\\n");return;}\n'),
    (' const char *seconds=behind(rest,"gps");\n unsigned what=', ' const char *seconds=behind(rest,"gps"),*step=behind(rest,"step");\n unsigned what=!strncmp(rest,"why",4)?0U:step?4U:'),
    ('usage: modem yes | modem ch |', 'usage: modem why | modem step 1..6 | modem yes | modem ch |'),
    (' if(!OSCompareAndSwap(0,1,&modemBusy)){modem_say("modem: still running (modem stop)\\n");return;}\n if(what==1U)dsAllowed=true;\n',
     ' unsigned wanted=step?number(&step):0U;\n'
     ' if(what==4U){\n'
     '  int cell=0;(void)PE_parse_boot_argn("leo_cell",&cell,sizeof(cell));\n'
     '  if(cell||atMode){modem_say("modem: the steps need a start with leo_cell=0 and leo_at=0\\n");return;}\n'
     '  if(atStep==99U){modem_say("modem: it fell into RESET. Switch the phone off and on first\\n");return;}\n'
     '  if(wanted<1U||wanted>6U||(wanted>atStep+1U&&!(wanted==4U&&atStep==2U))){modem_say("modem: refused, passed so far: %u. One step after the other, only step 3 may be left out\\n",atStep);return;}\n'
     ' }\n'
     ' if(!OSCompareAndSwap(0,1,&modemBusy)){modem_say("modem: still running (modem stop)\\n");return;}\n'),
    (' if(!modemSeconds)modemSeconds=120;if(modemSeconds<10U)modemSeconds=10;if(modemSeconds>900U)modemSeconds=900;\n',
     ' if(!modemSeconds)modemSeconds=120;if(modemSeconds<10U)modemSeconds=10;if(modemSeconds>900U)modemSeconds=900;\n'
     ' if(what==4U)modemSeconds=wanted;else if(!what)modemSeconds=!strncmp(rest,"why",4); /* `why` and `ch` share the way that opens nothing */\n'),
]
CELL = [
    (' if(!chan_send(&chAt,text,len))return AT_CHANNEL;\n const uint64_t start', ' if(modem_reset()||!chan_send(&chAt,text,len))return AT_CHANNEL;\n const uint64_t start'),
    ('  if(!chan_pump(&chAt)&&!chan_is_open(&chAt)){result=AT_CHANNEL;break;}\n', '  if((!chan_pump(&chAt)&&!chan_is_open(&chAt))||modem_reset()){result=AT_CHANNEL;break;}\n'),
    (' if(!dsAllowed||!chan_open(&chAt,"DS",0,2000))return false;\n', ' if(!dsAllowed||!at_open())return false;\n'),
    (' if(!cellMode)return;\n IOLockLock(cellLock);\n *s=cellNow;\n', ' if(!cellMode||!dsAllowed)return;                                  /* locked: no rows in Settings, leo-cell ends */\n IOLockLock(cellLock);\n *s=cellNow;\n'),
]
FILES = ((A, 'IOS6LeoModem.h', MODEM), (A, 'IOS6LeoCell.h', CELL))


def change(undo, read=lambda p: open(p, 'rb').read()):
    done = {}
    for folder, name, edits in FILES:
        p = os.path.join(folder, name)
        raw = read(p)
        crlf = b'\r\n' in raw
        t = raw.decode('utf-8').replace('\r\n', '\n')
        for old, new in [(b, a) for a, b in reversed(edits)] if undo else edits:
            if t.count(old) != 1:
                raise SystemExit('%s: found %d times: %.70r' % (name, t.count(old), old))
            t = t.replace(old, new)
        done[p] = (t.replace('\n', '\r\n') if crlf else t).encode('utf-8')
    return done


if __name__ == '__main__':
    what = sys.argv[1] if len(sys.argv) > 1 else ''
    new = change(what == 'undo')
    for p, t in new.items():
        if what in ('write', 'undo'):
            open(p, 'wb').write(t)
        elif what == 'out':
            open(os.path.join(sys.argv[2], os.path.basename(p)), 'wb').write(t)
    print({'write': 'written', 'undo': 'taken back', 'out': 'copies made'}.get(what, 'all places found, nothing written'))
