r"""apply.py [write|undo|out DIR]   second, stricter version of the AT channel steps. No argument = only look whether all places are found.
On top of cell\safe\apply.py (already in the tree); undo this one first. Changes IOS6LeoModem.h, IOS6LeoCell.h, IOS6LeoCall.h, leo_calls.h.
Off by default: without the boot argument leo_modem2=1 nothing can open DS at all, not even leo_at or leo_cell. With it, DS is opened only by a typed
`modem step 1`, and nothing opens it a second time in the same start. The steps also run with leo_cell and leo_call set; both stay locked, and take no
orders, until step 6 has passed. New: `call answer`. No number is blocked (owner, 26 Dec); tests must never dial an emergency number. New: `modem look` (reads shared memory only), AT@BRIC=0 can no longer be left out before the first AT+CFUN and needs ` yes`,
and every step keeps a time line of what the modem changed."""
import os
import sys
HERE = os.path.dirname(os.path.abspath(__file__))
X = os.path.normpath(os.path.join(HERE, '..', '..', 'xnu-hd2', 'xnu'))
A = os.path.join(X, 'iokit', 'Drivers', 'KernelBuiltIn', 'ARM', 'AppleARMPlatform')

TRACE = r"""/* Time line of a step: the eight SMSM words, the modem's side of DS and how far it has read our bytes. Changes only, nothing is written. */
struct AtTrace{uint32_t ms,word,was,is;};
static AtTrace atLine[24];static unsigned atLines,atLost;static uint32_t atSeen[10];static bool atTracing;static uint64_t atFrom;
static uint32_t trace_word(uint32_t smsm,unsigned i){return i<8U?sr32(smsm+4U*i):!chAt.size?0U:sr32(i==8U?chAt.rx+HC_STATE:chAt.tx+HC_TAIL);}
static void trace_look(bool first)
{
 uint32_t n=0,s=smem_item(SMEM_SMSM_STATE,&n);if((!atTracing&&!first)||!s||n<32U)return;
 for(unsigned i=0;i<10U;i++){
  const uint32_t v=trace_word(s,i);if(!first&&v!=atSeen[i]){
   if(atLines<24U){AtTrace *t=&atLine[atLines++];t->ms=(uint32_t)((now_ns()-atFrom)/MS);t->word=i;t->was=atSeen[i];t->is=v;}else atLost++;
  }
  atSeen[i]=v;
 }
}
static void trace_begin(void){atLines=atLost=0;atFrom=now_ns();trace_look(true);atTracing=true;}
static void trace_end(void)
{
 static const char *const name[10]={"smsm apps","smsm modem","smsm dsp","smsm apps-dem","smsm modem-dem","smsm dsp-dem","smsm power-dem","smsm time-dem","DS modem state","DS modem has read to"};
 trace_look(false);atTracing=false;
 for(unsigned i=0;i<atLines;i++)modem_say("  %u ms %s %x -> %x\n",atLine[i].ms,name[atLine[i].word],atLine[i].was,atLine[i].is);
 if(atLost)modem_say("  %u more changes not kept\n",atLost);
}
/* `modem look`: may step 1 be tried? Reads shared memory only, opens and sends nothing. */
static bool modem_look(bool say)
{
 uint32_t n=0,s=smem_item(SMEM_SMSM_STATE,&n);bool ok=s&&n>=32U&&!modem_reset()&&sr32(0x14U)==1U;
 if(say&&s&&n>=32U)modem_say("smsm %x %x %x, dem %x %x %x %x %x; mailbox ready=%x\n",sr32(s),sr32(s+4),sr32(s+8),sr32(s+12),sr32(s+16),sr32(s+20),sr32(s+24),sr32(s+28),sr32(0x14U));
 if(say){
  static const uint16_t id[5]={6,333,336,408,409};static const char *const what[5]={"error message","interrupt masks","radio log","crash log","trace log"};
  for(unsigned i=0;i<5U;i++){uint32_t size=0;(void)smem_item(id[i],&size);modem_say(" item %u %s: %u bytes\n",(unsigned)id[i],what[i],size);}
 }
 static LeoChan c; /* 2 KB: not on the stack */
 if(!chan_find(&c,"DS",0)){ok=false;if(say)modem_say(" DS is not in the table\n");}
 else{
  const uint32_t mine=sr32(c.tx+HC_STATE),his=sr32(c.rx+HC_STATE);
  if(say)modem_say(" DS cid=%u ours=%u modem=%u, waiting for the modem %u bytes, for us %u bytes\n",c.cid,mine,his,(sr32(c.tx+HC_HEAD)-sr32(c.tx+HC_TAIL))&(c.size-1U),(sr32(c.rx+HC_HEAD)-sr32(c.rx+HC_TAIL))&(c.size-1U));
  if(chAt.ready?mine!=SS_OPENED||his!=SS_OPENED:mine!=SS_CLOSED||his!=SS_OPENING)ok=false;
 }
 if(say)modem_say("look: %s\n",!ok?"NOT as in a healthy start, do not go on":chAt.ready?"healthy, DS is open":"as in every healthy start so far");
 return ok;
}
"""
OPEN_OLD = r"""/* The AT channel for `modem` and `cell`. With leo_at=2 or 3 the first use in a start sends what HTC-side Linux sends first after a start from MAGLDR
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
"""
OPEN_NEW = r"""/* The AT channel for `modem`, `cell` and `call`: the one that `modem step 1` opened. Never opened here: a channel that went away stays away,
 * a second opening would come without AT@BRIC=0 before the next command. Then: phone off and on, steps again. */
static bool at_open(void){return dsAllowed&&!modem_reset()&&chAt.ready&&chan_is_open(&chAt);}
"""
EDITS = [
    (OPEN_OLD, OPEN_NEW),
    (' * Boot argument leo_at: 0 or missing = the channel stays shut until `modem step 1` to 6 have passed in this start; 1 = open; 2, 3 = see at_open(). */\nstatic int atMode;static volatile bool dsAllowed;\n',
     ' * No boot argument opens it: leo_modem2=1 only permits typing `modem step 1` to 6, and it stays shut until all six have passed in this start. */\n'
     'static bool stepsOn;static volatile bool dsAllowed;static void trace_look(bool first);\n'),
    (' int at=0;(void)PE_parse_boot_argn("leo_at",&at,sizeof(at));if(at>=1&&at<=3){atMode=at;dsAllowed=true;}\n',
     ' int at=0;(void)PE_parse_boot_argn("leo_modem2",&at,sizeof(at));stepsOn=at==1; /* leo_at is no longer read */\n'),
    ('  if((!chan_pump(&chAt)&&!chan_is_open(&chAt))||modem_reset()){result=AT_CHANNEL;break;}\n  for(uint32_t i=0;i<chAt.accLen&&result==AT_TIMEOUT;i++){\n   char c=',
     '  trace_look(false);\n  if((!chan_pump(&chAt)&&!chan_is_open(&chAt))||modem_reset()){result=AT_CHANNEL;break;}\n  for(uint32_t i=0;i<chAt.accLen&&result==AT_TIMEOUT;i++){\n   char c='),
    ('/* `modem step N`. Each step only after the one before it passed in this start; 3 may be left out. A step passes when the modem answered and\n',
     TRACE + '/* `modem step N`. Each step only after the one before it passed in this start. A step passes when the modem answered with OK and\n'),
    (' modem_say("step %u: %s, then one minute of watching\\n"', ' if(n==1U&&(!modem_look(true)||!chan_find(&chAt,"DS",0)))return;\n trace_begin();\n modem_say("step %u: %s, then one minute of watching\\n"'),
    ('if(!chan_open(&chAt,"DS",0,2000)){modem_say("step 1: DS did not open', 'if(!chan_open(&chAt,"DS",0,2000)){trace_end();modem_say("step 1: DS did not open'),
    ('!chan_is_open(&chAt)){modem_say("step %u: the AT channel is closed\\n",n);return;}', '!chan_is_open(&chAt)){trace_end();modem_say("step %u: the AT channel is closed\\n",n);return;}'),
    ('  gps_pump();\n  while(chan_pump(&chAt)||chAt.accLen){for', '  gps_pump();trace_look(false);\n  while(chan_pump(&chAt)||chAt.accLen){for'),
    ('  IOSleep(50);\n }\n if(modem_reset()){\n  atStep=99;', '  IOSleep(10);\n }\n trace_end();\n if(modem_reset()){\n  atStep=99;'),
    ('  IOSleep(500);modem_why();return;\n', '  IOSleep(500);modem_why();why_text("radio log (item 336)",336,2000);why_text("trace log (item 409)",409,2000);return;\n'),
    (' if(modemStop||r==AT_TIMEOUT||r==AT_CHANNEL||!chan_is_open(&chAt)){modem_say("step %u: not passed (%s), no RESET so far\\n",n,modemStop?"stopped":"no answer");return;}\n',
     ' /* Step 6 with the radio off: the SIM has no power, the modem answers +CME ERROR (phone, 26 Dec). That is an answer, not a fault. */\n'
     ' if(n==6U&&r==AT_CME){modem_say("step 6: the SIM cannot be read while the radio is off, the modem answered properly\\n");r=AT_OK;}\n'
     ' if(modemStop||r!=AT_OK||!chan_is_open(&chAt)){modem_say("step %u: not passed (%s), no RESET so far\\n",n,modemStop?"stopped":r==AT_OK?"DS closed":at_why(r));return;}\n'),
    ('else if(modemSeconds)modem_why();else modem_channels();', 'else if(modemSeconds==2U){modem_channels();(void)modem_look(true);}else if(modemSeconds)modem_why();else modem_channels();'),
    ('"Locked. First `modem why`, then one at a time `modem step 1` to `modem step 6`; stop at the first RESET\\n"', '"Locked. `modem look` only reads. With leo_modem2=1: one at a time `modem step 1` to `modem step 6`; stop at the first RESET\\n"'),
    (' unsigned what=!strncmp(rest,"why",4)?0U:', ' const bool look=!strncmp(rest,"look",5);unsigned what=look||!strncmp(rest,"why",4)?0U:'),
    ('usage: modem why | modem step 1..6 |', 'usage: modem look | modem why | modem step 1..6 |'),
    ('  int cell=0;(void)PE_parse_boot_argn("leo_cell",&cell,sizeof(cell));\n  if(cell||atMode){modem_say("modem: the steps need a start with leo_cell=0 and leo_at=0\\n");return;}\n',
     '  if(!stepsOn){modem_say("modem: the steps need a start with leo_modem2=1\\n");return;}\n'),
    ('  if(wanted<1U||wanted>6U||(wanted>atStep+1U&&!(wanted==4U&&atStep==2U))){modem_say("modem: refused, passed so far: %u. One step after the other, only step 3 may be left out\\n",atStep);return;}\n',
     '  if(wanted!=atStep+1U||wanted>6U){modem_say("modem: refused, passed so far: %u. One step after the other, each once\\n",atStep);return;}\n'
     '  while(*step==\' \')step++;\n'
     '  if(wanted==3U&&strncmp(step,"yes",4)){modem_say("modem: step 3 sends AT@BRIC=0, whose meaning is not documented. Only with the owner\'s yes, asked now: modem step 3 yes\\n");return;}\n'),
    ('else if(!what)modemSeconds=!strncmp(rest,"why",4);', 'else if(!what)modemSeconds=look?2U:!strncmp(rest,"why",4);'),
]
CELL = [
    (' if(!cellMode||s->version!=(unsigned)LEO_CELL_VERSION)return -1;\n', ' if(!cellMode||!dsAllowed||s->version!=(unsigned)LEO_CELL_VERSION)return -1; /* locked: no order waits for step 6 */\n'),
    (' if(!cellMode||s->version!=(unsigned)LEO_CELL_VERSION||s->apn[0]', ' if(!cellMode||!dsAllowed||s->version!=(unsigned)LEO_CELL_VERSION||s->apn[0]'),
]
CALL = [
    ('{return callM?leo_calls_set(callM,s):-1;}', '{return callM&&dsAllowed?leo_calls_set(callM,s):-1;}'),
    ('/* call | call watch on|off | call hang | call allow [yes] */', '/* call | call watch on|off | call answer | call hang | call allow [yes] */'),
    (' else if(!strncmp(what,"hang",5)){', ' else if(!strncmp(what,"answer",7)){s->key=LEO_CALL_ANSWER;r=ios6leo_call_set(s);}\n else if(!strncmp(what,"hang",5)){'),
    ('call watch on|off | call hang | call allow (the last two need leo_call=2)', 'call watch on|off | call answer | call hang | call allow (the last three need leo_call=2)'),
]
CALLS = []          # the owner's word of 26 Dec: dialling as in the original, no number is blocked
FILES = {'IOS6LeoModem.h': EDITS, 'IOS6LeoCell.h': CELL, 'IOS6LeoCall.h': CALL, 'leo_calls.h': CALLS}


def read(name):
    return open(os.path.join(A, name), 'rb').read()


def change(undo, name, raw=None):
    raw = read(name) if raw is None else raw
    crlf = b'\r\n' in raw
    t = raw.decode('utf-8').replace('\r\n', '\n')
    for old, new in [(b, a) for a, b in reversed(FILES[name])] if undo else FILES[name]:
        if t.count(old) != 1:
            raise SystemExit('%s: found %d times: %.90r' % (name, t.count(old), old))
        t = t.replace(old, new)
    return (t.replace('\n', '\r\n') if crlf else t).encode('utf-8')


if __name__ == '__main__':
    what = sys.argv[1] if len(sys.argv) > 1 else ''
    if what not in ('', 'write', 'undo', 'out'):
        raise SystemExit(__doc__)
    new = {n: change(what == 'undo', n) for n in FILES}    # all places first, then writing
    if what:
        for n, b in new.items():
            open(os.path.join(sys.argv[2] if what == 'out' else A, n), 'wb').write(b)
    print({'write': 'written', 'undo': 'taken back', 'out': 'copies made'}.get(what, 'all places found, nothing written'))
