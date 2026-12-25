"""apply_next.py [write [my-lock] | undo [my-lock] | out DIR]   GPS: a record of every session, repair of a silent receiver, time for the start.
Goes on a tree that has gps\\apply.py and hd2-settings\\mem\\kernel\\apply_gps.py (B10c and later). Without a word: check only.
Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours. Undo puts exactly the old text back. Notes: gps\\NOTES-1225.txt.

ALWAYS (with leo_gps)
 - `gps log`: the last eight sessions of this boot, also in the kernel log: who asked, how long, signals, first position, error, pauses.
 - no sentence from the receiver for 30 s: session closed and opened anew after 3 s (error -15). The same short pause after a modem restart (-14).
 - after a session the modem's late callbacks are answered until 0.4 s are quiet (3 s at most), before: 0.2 s and then nobody.
 - a search for iOS lasts 15 minutes before the pause, before: 10.
- the receiver's calls have their own packet count. RESUME_TX for any other partner of the modem (its callbacks, the sound) set the shared
   one back, so after some sessions a sixth packet went out without asking for a confirmation. Linux counts per partner.
ONLY WITH leo_gps_time=1 (not tried on a phone)
 - the phone's clock is given to the receiver before the search, as Android's library for this phone does. Only when the clock is later than
   1 December 2026. If the modem refuses, the search goes on without it. No network, no position, no radio, no NV access.
Never printed: a position, or the receiver's time."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
GPS, MOD = A + 'IOS6LeoGPS.h', A + 'IOS6LeoModem.h'

EDITS = [
    (MOD, 'gpsSky,gpsTxOther;\n', 'gpsSky,gpsTxOther,gpsTx;\n'),
    (MOD, 'gpsServer=false;gpsTxOther=0;', 'gpsServer=false;gpsTxOther=gpsTx=0;'),
    (MOD, ' else if(cmd==RR_NEW_SERVER&&size>=20U&&get32(p+4)==0x3000005bU',
     ' else if(cmd==RR_RESUME_TX&&size>=12U){if(pdsmFound&&get32(p+8)==pdsmCid)gpsTx=0;}\n else if(cmd==RR_NEW_SERVER&&size>=20U&&get32(p+4)==0x3000005bU'),
    (MOD, 'cid==pdsmCid?&rrTx:&gpsTxOther;', 'cid==pdsmCid?&gpsTx:&gpsTxOther;'),
    (MOD, ' while(rrTx>=5U&&now_ns()-start<300ULL*MS)', ' while(gpsTx>=5U&&now_ns()-start<300ULL*MS)'),
    (GPS, 'GPS_SEARCH_S=600,', 'GPS_SEARCH_S=900,GPS_SILENT_S=30,GPS_RUNS=8,'),
    (GPS, 'static void gps_register(void)\n{\n (void)PE_parse_boot_argn("leo_gps",&gpsMode,sizeof(gpsMode));\n', '''/* One session. Seconds count from the start of the search; 0 = never. No position, no satellite time. */
struct GPSRun{char who;int error,clock;unsigned began,seconds,signal,position,heard,best,used,lines,gap;};
static GPSRun gpsRun[GPS_RUNS];static unsigned gpsRuns;static int gpsClock; /* leo_gps_time */
static GPSRun *gps_now(void){return &gpsRun[(gpsRuns-1U)%GPS_RUNS];}
static void gps_run_text(const GPSRun *r,unsigned n,char *t,unsigned cap)
{
 snprintf(t,cap,"gps run %u: by %s at %u s, %u s long, signal after %u, position after %u, most heard %u, best %u dB, used %u, lines %u, longest stop %u ms, time given %d, error %d\\n",
          n,r->who=='i'?"iOS":r->who=='p'?"the page":"serial",r->began,r->seconds,r->signal,r->position,r->heard,r->best,r->used,r->lines,r->gap,r->clock,r->error);
}

static void gps_register(void)
{
 (void)PE_parse_boot_argn("leo_gps",&gpsMode,sizeof(gpsMode));
 (void)PE_parse_boot_argn("leo_gps_time",&gpsClock,sizeof(gpsClock));
'''),
    (GPS, '  if(index==total){for(unsigned i=0;i<gpsSatsNew;i++)gpsSat[i]=gpsSatNew[i];gpsSats=gpsSatsNew;}\n',
     '''  if(index==total){
   GPSRun *r=gps_now();unsigned heard=0;
   for(unsigned i=0;i<gpsSatsNew;i++){gpsSat[i]=gpsSatNew[i];if(gpsSat[i].db)heard++;if(gpsSat[i].db>r->best)r->best=gpsSat[i].db;}
   gpsSats=gpsSatsNew;if(heard>r->heard)r->heard=heard;
  }
'''),
    (GPS, '/* Start, loop, stop. 0 = ended', '''/* The phone's clock for the receiver: client 0xb and call 0x1e of Android's libgps for this phone (leo-gps-rpc.c,
 * gps_xtra_inject_time_info). That client also gets the modem's requests for orbit files; they are answered and
 * nothing is fetched. 1 = taken, 0 = not tried, other = the modem's error. */
static uint32_t gpsClockId;
static int gps_give_time(void)
{
 clock_sec_t s=0;clock_usec_t us=0;uint32_t x=0,client=0xbU;
 if(!gpsClock)return 0;
 clock_get_calendar_microtime(&s,&us);
 if((uint32_t)s<1796083200U)return 0;                            /* before 1 December 2026: the clock was never set */
 int e=gps_call(2,&client,1,&x);
 if(e||(int)x<=0)return e?e:-12;
 gpsClockId=x;
 const uint32_t reg[6]={gpsClockId,0,3,0,7,0};
 e=gps_call(7,reg,6,&x);if(!e)e=gps_call(9,&gpsClockId,1,&x);
 if(e)return e;
 clock_get_calendar_microtime(&s,&us);
 const uint64_t ms=(uint64_t)(uint32_t)s*1000ULL+(uint32_t)us/1000U;
 const uint32_t give[9]={0,gpsClockId,0,1,(uint32_t)(ms>>32),(uint32_t)ms,3000,1,1}; /* right to 3 s */
 e=gps_call(0x1e,give,9,&x);
 return e?e:1;
}
/* Start, loop, stop. 0 = ended'''),
    (GPS, ' bool session=false;\n if(!e){session=true;e=gps_call(11,get,29,&x);}\n uint64_t asked=now_ns(),lost=asked,told=asked;start=asked;gpsNow.state=GPS_SEARCHING;\n',
     ''' bool session=false;GPSRun *run=gps_now();gpsClockId=0;
 if(!e){run->clock=gps_give_time();session=true;e=gps_call(11,get,29,&x);}
 uint64_t asked=now_ns(),lost=asked,told=asked,turn=asked,heard=asked;start=asked;gpsNow.state=GPS_SEARCHING;
 unsigned lines=fix.sentences;
'''),
    (GPS, '  gps_pump();gps_read();\n  /* The modem has greeted anew', '''  gps_pump();gps_read();
  {
   const uint64_t at=now_ns(),stop=at-turn;turn=at;
   if(stop>100ULL*MS){unsigned ms=stop<4000ULL*1000ULL*MS?(unsigned)(stop/MS):4000000U;if(ms>run->gap)run->gap=ms;}
   if(stop>=5000ULL*MS)heard=at;                                   /* this thread stood still, not the receiver */
   if(fix.sentences!=lines){run->lines+=fix.sentences-lines;lines=fix.sentences;heard=at;}
   else if(at-heard>=(uint64_t)GPS_SILENT_S*1000ULL*MS){e=-15;break;}
  }
  /* The modem has greeted anew'''),
    (GPS, '  if(good)lost=t;\n', '''  if(good)lost=t;
  run->seconds=gpsNow.seconds;
  if(run->heard&&!run->signal){run->signal=gpsNow.seconds?gpsNow.seconds:1U;IOLog("leo-gps: first signal after %u s, %u dB\\n",run->signal,run->best);}
  if(good){
   if(fix.used>run->used)run->used=fix.used;
   if(!run->position){run->position=gpsNow.seconds?gpsNow.seconds:1U;IOLog("leo-gps: position known after %u s, %u satellites used\\n",run->position,fix.used);}
  }
'''),
    (GPS, ' (void)gps_call(10,&id,1,&x);(void)gps_call(3,&id,1,&x);\n for(unsigned i=0;i<10;i++){gps_pump();IOSleep(20);}               /* answers to the last callbacks */\n',
     ''' (void)gps_call(10,&id,1,&x);(void)gps_call(3,&id,1,&x);
 if(gpsClockId){(void)gps_call(10,&gpsClockId,1,&x);(void)gps_call(3,&gpsClockId,1,&x);gpsClockId=0;}
 /* answers to the last callbacks: a task of the modem waits for each, and after this nobody looks */
 {unsigned calls=gpsCalls;for(unsigned i=0,quiet=0;i<150U&&quiet<20U;i++){gps_pump();if(gpsCalls!=calls){calls=gpsCalls;quiet=0;}else quiet++;IOSleep(20);}}
'''),
    (GPS, ' bool manual=modemEmit!=0;\n int e=modem_bring_up(true)?gps_session():-13;\n', ''' bool manual=modemEmit!=0;
 gpsRuns++;GPSRun *run=gps_now();bzero(run,sizeof(*run));
 run->who=manual?'s':gps_manual()?'p':'i';run->began=(unsigned)(now_ns()/(1000ULL*MS));
 int e=modem_bring_up(true)?gps_session():-13;
 run->error=e==GPS_NO_FIX?0:e;
 {char t[320];gps_run_text(run,gpsRuns,t,sizeof(t));IOLog("leo-%s",t);}
'''),
    (GPS, ' if(e)(void)gps_wait_wanted((e==GPS_NO_FIX?(unsigned)GPS_REST_S:30U)*1000U);\n',
     ' if(e)(void)gps_wait_wanted((e==GPS_NO_FIX?(unsigned)GPS_REST_S:e==-14||e==-15?3U:30U)*1000U);\n'),
    (GPS, '/* gps | gps on [S] | gps sat | gps off | gps auto */\n', '/* gps | gps on [S] | gps sat | gps log | gps off | gps auto */\n'),
    (GPS, ' if(*rest){emit("usage: gps | gps on [SECONDS] | gps sat | gps off | gps auto\\n");return;}\n',
     ''' if(!strncmp(rest,"log",3)){
  char line[320];const unsigned n=gpsRuns;
  if(!n)emit("gps: the receiver was not on since the start of the phone\\n");
  for(unsigned i=n>GPS_RUNS?n-GPS_RUNS:0U;i<n;i++){
   gps_run_text(&gpsRun[i%GPS_RUNS],i+1U,line,sizeof(line));
   for(const char *p=line;*p;){unsigned k=0;while(*p&&k<sizeof(t)-1U)t[k++]=*p++;t[k]=0;emit(t);}
  }
  return;
 }
 if(*rest){emit("usage: gps | gps on [SECONDS] | gps sat | gps log | gps off | gps auto\\n");return;}
'''),
]


def read(p):
    with open(p, 'rb') as f:
        return f.read()


def build(undo=False):
    texts, bad = {}, 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
        t = texts.setdefault(path, read(path))
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and t.count(b)):
            print('NO SINGLE MATCH', os.path.basename(path), t.count(a), repr(old[:80]))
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
