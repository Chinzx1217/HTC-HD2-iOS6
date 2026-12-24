"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   Wi-Fi: false "link down" events no longer end a good link.
On top of wifi-drop\\hold\\apply.py. Without a word: check only. Refuses while out\\BUILD.lock exists; `my-lock` = the
lock is yours. Undo this one before hold. Boot argument leo_wifi_hold=0 = the old behaviour (but see the last point).

Seen on the phone on 24-12 (out\\phone-gl-4.txt): after the access point had thrown the phone off once, the chip sent
LINK with flag 0 every 3 to 5 s, also while joined and even after WLC_DOWN. Each one ended the link, or a join on its way.
 - the check of wifi-drop\\hold is on by default
 - LINK down before this join had its LINK up is not taken for a failed join (the 30 s limit and real refusals stay)
 - 5 such false events within a minute on a link that carries little: the chip is switched off and on; also after 2 short
   links in a row (was 4). 30 minutes apart, 48 times per boot (was 6)
 - a link lost in the dark: the chip's normal power mode comes back with the next link in the light
Log: BOOTWIFI hold kept=...  BOOTWIFI radio restarted after false link-down events (N)"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(HERE))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
H, C, WIFI = A + 'leo_wifi_sdio.h', A + 'leo_wifi_sdio.c', A + 'IOS6LeoWiFiController.cpp'


def after(path, at, add):
    return path, at, at + add


# (file, old text, new text)
EDITS = [
    (H, 'struct leo_wifi_short {uint32_t link,attempt,count,restarts;uint64_t since,restart_at;};\n',
     'struct leo_wifi_short {uint32_t link,attempt,count,restarts,kept,tx;uint64_t since,restart_at,kept_at;};\n'),
    (H, ' * when the radio should be restarted: 4 in a row, 30 minutes apart, 6 a boot. */\n',
     ' * when the radio should be restarted: 2 in a row, 30 minutes apart, 48 a boot. */\n'),
    after(H, 'int leo_wifi_short_links(struct leo_wifi_short *,uint32_t link,uint32_t attempt,int wanted,uint64_t now);\n',
          '/* 1: 5 false link-down events (kept = stats.hold_kept) within a minute in which less than 30 frames were sent. */\n'
          'int leo_wifi_false_downs(struct leo_wifi_short *,uint32_t link,uint32_t kept,uint32_t tx,uint64_t now);\n'),
    after(C, '   if(s->hold_on&&s->stats.link_up&&session_hold_event(s,type,status,reason,net16(bytes+26),mac))return;\n',
          '   /* Down before this join was up: old news of the chip, not a refusal (that is SET_SSID, deauth or the 30 s). */\n'
          '   if(s->hold_on&&type==16U&&!s->stats.link_up&&!s->stats.raw_link&&!((net16(bytes+26)&1U)&&status==0U))return;\n'),
    (C, ' if(link||!wanted||k->count<4U||k->restarts>=6U||(k->restarts&&now-k->restart_at<1800000000000ULL))return 0;\n'
        ' k->count=0;++k->restarts;k->restart_at=now;return 1;\n}\n',
     ' if(link||!wanted||k->count<2U||!short_restart(k,now))return 0;\n'
     ' k->count=0;return 1;\n}\n'
     'int leo_wifi_false_downs(struct leo_wifi_short *k,uint32_t link,uint32_t kept,uint32_t tx,uint64_t now)\n'
     '{\n'
     ' if(!link||kept<k->kept||now-k->kept_at>=60000000000ULL){k->kept=kept;k->tx=tx;k->kept_at=now;return 0;}\n'
     ' if(kept-k->kept<5U||tx-k->tx>=30U||!short_restart(k,now))return 0;\n'
     ' k->kept=kept;k->count=0;return 1;\n'
     '}\n'),
    (C, 'int leo_wifi_short_links(struct leo_wifi_short *k,uint32_t link,uint32_t attempt,int wanted,uint64_t now)\n{\n',
     'static int short_restart(struct leo_wifi_short *k,uint64_t now)\n'
     '{\n'
     ' if(k->restarts>=48U||(k->restarts&&now-k->restart_at<1800000000000ULL))return 0;\n'
     ' ++k->restarts;k->restart_at=now;return 1;\n'
     '}\n'
     'int leo_wifi_short_links(struct leo_wifi_short *k,uint32_t link,uint32_t attempt,int wanted,uint64_t now)\n{\n'),
    (WIFI, '  int holdLink=0;(void)PE_parse_boot_argn("leo_wifi_hold",&holdLink,sizeof(holdLink));\n',
     '  int holdLink=1;(void)PE_parse_boot_argn("leo_wifi_hold",&holdLink,sizeof(holdLink)); /* 0 = as before */\n'),
    (WIFI, '  bool dark=false,saving=false;uint32_t normalPower=0;\n',
     '  bool dark=false,saving=false,savingLeft=false;uint32_t normalPower=0;\n'),
    (WIFI, '''    else if(dark!=saving&&!scanPhase){
     int power=leo_wifi_session_power_save(session,dark?1:0,&normalPower);
     if(power&&power!=-19)result=power;
     saving=dark;
''',
     '''    else if((dark!=saving||(savingLeft&&!dark))&&!scanPhase){
     /* savingLeft: the chip still has our value from a link that was lost in the dark; it is not the normal one */
     uint32_t normal=normalPower;int power=leo_wifi_session_power_save(session,dark?1:0,&normalPower);
     if(dark&&savingLeft)normalPower=normal;
     if(power&&power!=-19)result=power;
     if(!dark)savingLeft=false;else if(!power)savingLeft=true;
     saving=dark;
'''),
    (WIFI, '''    lastFault=-30;break; /* run() switches off and joins again in 3 s */
   }
''',
     '''    lastFault=-30;break; /* run() switches off and joins again in 3 s */
   }
   if(holdLink==1&&leo_wifi_false_downs(&shortLinks,link,stats.hold_kept,stats.tx_completed,now(this))){
    IOLog("BOOTWIFI radio restarted after false link-down events (%u)\\n",shortLinks.restarts);
    lastFault=-30;break;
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
