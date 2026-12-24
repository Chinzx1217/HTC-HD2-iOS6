"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   Wi-Fi events in the log: why a connection ends.
Without a word: check only. Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours.
Undo puts exactly the old text back. Places are found by their text, so other changes to the same files do not matter.

Measurement only: joining, retrying and dropping stay exactly as they are. The only new thing asked of the radio is
event 19 (ROAM), which the Linux driver of this phone asks for too. New log line, at most 400 per boot, no names or
addresses in it:
  BOOTWIFI event type=6 status=0 reason=7 linkflag=0 ours=1 joined=1 up=1
type    0 network set, 5 we left (deauth), 6 access point sent us away (deauth), 11 we left (disassoc),
        12 access point sent us away (disassoc), 16 link (linkflag 1 up, 0 down), 19 roam, 46 key state (status 6 = keyed)
reason  types 5, 6, 11, 12: the 802.11 reason number; 19: 2 after deauth, 3 after disassoc, 4 beacons lost
ours    the event names the access point we are connected to; joined / up: our state just before the event"""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
H, C, WIFI = A + 'leo_wifi_sdio.h', A + 'leo_wifi_sdio.c', A + 'IOS6LeoWiFiController.cpp'


def before(path, at, add):
    return path, at, add + at


def after(path, at, add):
    return path, at, at + add


# (file, old text, new text)
EDITS = [
    after(H, ' uint32_t candidate_flags,qualification_phase,last_cdc_command;\n',
          ' /* Last eight firmware events: type, status, reason (255 = more), bits:\n'
          '  * 1 link flag, 2 names our access point, 4 joined, 8 link was up. */\n'
          ' uint32_t event_count;uint8_t event_ring[8][4];\n'),
    before(C, 'static void session_payload(struct leo_wifi_session *s,unsigned channel,const uint8_t *bytes,uint32_t size){\n',
           '''/* Log only: nothing reads this back to decide anything. */
static void session_note_event(struct leo_wifi_session *s,uint32_t type,uint32_t status,uint32_t reason,uint32_t flags,const uint8_t *mac){
 uint8_t *e;if(type>255U||type==26U)return; /* 26: scan finished */
 e=s->stats.event_ring[s->stats.event_count&7U];
 e[0]=(uint8_t)type;e[1]=(uint8_t)(status>255U?255U:status);e[2]=(uint8_t)(reason>255U?255U:reason);
 e[3]=(uint8_t)((flags&1U)|((s->ssid_ok&&same_mac(mac,s->bssid))?2U:0U)|(s->stats.association?4U:0U)|(s->stats.link_up?8U:0U));
 ++s->stats.event_count;
}
'''),
    after(C, '   if(type==18U)type=16U;\n', '   session_note_event(s,type,status,reason,net16(bytes+26),mac);\n'),
    (C, 'static const uint8_t events[]={0,5,6,11,12,16,18,26,46};', 'static const uint8_t events[]={0,5,6,11,12,16,18,19,26,46};'),
    after(WIFI, '  bool dark=false,saving=false;uint32_t normalPower=0;\n',
          '  uint32_t eventsSeen=0;static uint32_t eventLines; /* the only worker thread; per boot */\n'),
    before(WIFI, '   publishRuntime(link?LEO_WIFI_RUNTIME_CONNECTED:(stats.association?LEO_WIFI_RUNTIME_JOINING:LEO_WIFI_RUNTIME_IDLE),&stats);\n',
           '''   if(stats.event_count-eventsSeen>8U)eventsSeen=stats.event_count-8U;
   for(;eventsSeen!=stats.event_count;++eventsSeen){
    const uint8_t *v=stats.event_ring[eventsSeen&7U];if(eventLines>=400U)continue;
    ++eventLines;IOLog("BOOTWIFI event type=%u status=%u reason=%u linkflag=%u ours=%u joined=%u up=%u\\n",
     v[0],v[1],v[2],v[3]&1U,(v[3]>>1)&1U,(v[3]>>2)&1U,(v[3]>>3)&1U);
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
