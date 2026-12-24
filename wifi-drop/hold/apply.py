"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   Wi-Fi: ask the radio before giving a connection up (leo_wifi_hold=1).
On top of wifi-drop\\apply.py (the event log), which must be in the tree. Without a word: check only. Refuses while
out\\BUILD.lock exists; `my-lock` = the lock is yours. Undo puts exactly the old text back (undo this one first).

Without leo_wifi_hold=1 in the boot arguments nothing changes. With it:
 - an event that used to end a working connection only starts a check. The link stays up while the firmware is asked for
   its current access point and, with a password, for its key state. Two good answers half a second apart: the link is
   kept (also on another access point of the same network). No good answer for 4 s: lost, exactly as before.
 - after 4 connections in a row that lasted under 20 s the radio is switched off and on (firmware loaded again), at most
   once in 30 minutes and 6 times per boot. `wifi` then shows fault=-30 for some seconds.
Log: BOOTWIFI hold kept=N roamed=N lost=N   and   BOOTWIFI radio restarted after short connections (N)"""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
H, C, WIFI = A + 'leo_wifi_sdio.h', A + 'leo_wifi_sdio.c', A + 'IOS6LeoWiFiController.cpp'


def before(path, at, add):
    return path, at, add + at


def after(path, at, add):
    return path, at, at + add


# (file, old text, new text)
EDITS = [
    after(H, ' uint32_t event_count;uint8_t event_ring[8][4];\n',
          ' uint32_t hold,hold_kept,hold_lost,hold_roamed; /* leo_wifi_hold=1: hold = being checked now */\n'),
    before(H, 'uint32_t leo_wifi_session_size(void);\n', '''/* leo_wifi_hold=1. Worker only. 1: a loss event starts a check in _qualify
 * instead of ending the link at once. Default 0, the old behaviour. */
void leo_wifi_session_hold(struct leo_wifi_session *,int);
/* Counts connections that end by themselves after less than 20 s. Returns 1
 * when the radio should be restarted: 4 in a row, 30 minutes apart, 6 a boot. */
struct leo_wifi_short {uint32_t link,attempt,count,restarts;uint64_t since,restart_at;};
int leo_wifi_short_links(struct leo_wifi_short *,uint32_t link,uint32_t attempt,int wanted,uint64_t now);
'''),
    after(C, ' uint8_t ssid[32],bssid[6],link_bssid[6],key_bssid[6];\n',
          ' uint32_t hold_on,hold_phase,hold_good,hold_events;uint64_t hold_start,hold_next;uint8_t hold_bssid[6];\n'),
    (C, '++s->association_epoch;s->join_request_sent=0;', '++s->association_epoch;s->stats.hold=0;s->join_request_sent=0;'),
    before(C, '/* Log only: nothing reads this back to decide anything. */\n', '''/* leo_wifi_hold=1, link up. 1: this event speaks against the link, so it is
 * checked by session_hold_step and not handled further. Everything else goes
 * its normal way. A LINK up from another access point is a roam: also checked. */
static int session_hold_event(struct leo_wifi_session *s,uint32_t type,uint32_t status,uint32_t reason,uint32_t flags,const uint8_t *mac){
 int up=(flags&1U)&&status==0U,wpa=s->stats.security==LEO_WIFI_SECURITY_WPA2_PSK;
 if(!((type==16U&&(!up||!same_mac(mac,s->link_bssid)))||(type==0U&&(status||!same_mac(mac,s->bssid)))||
      (type==46U&&wpa&&status!=6U)||((type==5U||type==6U||type==11U||type==12U)&&same_mac(mac,s->bssid))))return 0;
 if(type==46U)s->stats.supplicant_status=status;
 s->stats.association_status=status;s->stats.association_reason=reason;
 ++s->hold_events;s->hold_good=0;s->hold_phase=0;
 if(!s->stats.hold){s->stats.hold=1;s->hold_start=s->hold_next=s->io.now_ns(s->io.cookie);}
 return 1;
}
'''),
    before(C, '   /* Only LINK/SETSSID identify a peer. Stock 4.218.93.0 passes a NULL\n',
           '   if(s->hold_on&&s->stats.link_up&&session_hold_event(s,type,status,reason,net16(bytes+26),mac))return;\n'),
    before(C, '/* Worker-only control work, separate from the short data/event polling slice.\n', '''void leo_wifi_session_hold(struct leo_wifi_session *s,int on){if(session_valid(s))s->hold_on=on==1;}
/* One CDC query per call. WLC_GET_BSSID is refused by the firmware (-19) when
 * it is not associated; only transport errors are errors here. */
static int session_hold_step(struct leo_wifi_session *s,uint32_t us)
{
 uint8_t b[16];uint32_t n=0,i,seen=s->hold_events;int e,ok;uint64_t t=s->io.now_ns(s->io.cookie);
 if(t<s->hold_next)return 0;
 for(i=0;i<sizeof(b);i++)b[i]=0;
 if(!s->hold_phase){
  e=leo_wifi_session_ioctl(s,23,0,b,6,&n,us);if(e&&e!=-19)return e;
  ok=!e&&n==6U&&!(b[0]&1U)&&!zero_mac(b);
  if(ok){if(!same_mac(b,s->hold_bssid))s->hold_good=0;for(i=0;i<6;i++)s->hold_bssid[i]=b[i];}
  if(ok&&s->stats.security==LEO_WIFI_SECURITY_WPA2_PSK&&seen==s->hold_events&&s->stats.hold){s->hold_phase=1;return 0;}
 }else{
  s->hold_phase=0;for(i=0;i<16U;i++)b[i]=((const uint8_t*)"sup_auth_status")[i];
  e=leo_wifi_session_ioctl(s,262,0,b,16,&n,us);if(e&&e!=-19)return e;
  ok=!e&&n>=4U&&load_le32(b)==6U;
 }
 if(!s->stats.hold||!s->stats.link_up)return 0;
 if(seen!=s->hold_events)ok=0; /* another event came while the answer was on its way */
 t=s->io.now_ns(s->io.cookie);
 if(ok){
  if(++s->hold_good<2U){s->hold_next=t+500000000ULL;return 0;}
  if(!same_mac(s->hold_bssid,s->bssid))++s->stats.hold_roamed;
  for(i=0;i<6;i++)s->bssid[i]=s->link_bssid[i]=s->hold_bssid[i];
  s->ssid_ok=1;s->stats.raw_link=1;s->stats.hold=0;s->hold_good=0;++s->stats.hold_kept;return 0;
 }
 s->hold_good=0;
 if(t-s->hold_start>=4000000000ULL){++s->stats.hold_lost;association_clear(s);return 0;}
 s->hold_next=t+250000000ULL;return 0;
}
int leo_wifi_short_links(struct leo_wifi_short *k,uint32_t link,uint32_t attempt,int wanted,uint64_t now)
{
 if(link&&!k->link){k->since=now;k->attempt=attempt;}
 else if(!link&&k->link&&wanted&&attempt==k->attempt)k->count=now-k->since<20000000000ULL?k->count+1U:0U;
 k->link=link;
 if(link||!wanted||k->count<4U||k->restarts>=6U||(k->restarts&&now-k->restart_at<1800000000000ULL))return 0;
 k->count=0;++k->restarts;k->restart_at=now;return 1;
}
'''),
    before(C, ' if(s->stats.link_up||!session_link_candidate(s)){s->qualification_phase=0;return 0;}\n',
           ' if(s->stats.hold)return session_hold_step(s,us);\n'),
    after(WIFI, '#include <mach/mach_time.h>\n', '#include <pexpert/pexpert.h>\n'),
    after(WIFI, ' bool retryWanted;uint32_t retryCount;uint64_t retryAt;\n', ' leo_wifi_short shortLinks; /* leo_wifi_hold=1 */\n'),
    after(WIFI, '  retryWanted=false;retryCount=0;retryAt=0;\n', '  bzero(&shortLinks,sizeof(shortLinks));\n'),
    after(WIFI, '&io,&fw,LEO_WIFI_MAC_LOCAL_CONFIG,&session,&report);\n',
          '  int holdLink=0;(void)PE_parse_boot_argn("leo_wifi_hold",&holdLink,sizeof(holdLink));\n'
          '  if(!result)leo_wifi_session_hold(session,holdLink);\n'),
    after(WIFI, '  if(!stats.link_up){rssi=0;return;}\n', '  if(stats.hold)return; /* a refusal now would count as "no RSSI at all" */\n'),
    after(WIFI, '  uint32_t eventsSeen=0;static uint32_t eventLines; /* the only worker thread; per boot */\n',
          '  uint32_t holdsSeen=0;static uint32_t holdLines;shortLinks.link=0;\n'),
    before(WIFI, '   publishRuntime(link?LEO_WIFI_RUNTIME_CONNECTED:(stats.association?LEO_WIFI_RUNTIME_JOINING:LEO_WIFI_RUNTIME_IDLE),&stats);\n',
           '''   if(stats.hold_kept+stats.hold_lost!=holdsSeen){
    holdsSeen=stats.hold_kept+stats.hold_lost;
    if(holdLines<200U){++holdLines;IOLog("BOOTWIFI hold kept=%u roamed=%u lost=%u\\n",stats.hold_kept,stats.hold_roamed,stats.hold_lost);}
   }
   if(holdLink==1&&leo_wifi_short_links(&shortLinks,link,stats.association_attempt,joinEnabled,now(this))){
    IOLog("BOOTWIFI radio restarted after short connections (%u)\\n",shortLinks.restarts);
    lastFault=-30;break; /* run() switches off and joins again in 3 s */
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
