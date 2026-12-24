"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   Wi-Fi off by itself at lock, and "always keep Wi-Fi on".
On top of lock\\names.py, hold\\apply.py and fix\\apply.py. Without a word: check only. Refuses while out\\BUILD.lock
exists; `my-lock` = the lock is yours. Undo this one before fix.

Boot argument leo_wifi_lock=1 turns it on. Without it everything stays as it is and leoWifiAlwaysReady stays 0 (row
hidden). leo_wifi_always=1 only sets the first value of leoWifiAlwaysWish.
 - 30 s after the screen went dark the network is left once; no join until the screen lights, then at once
 - not with the cable in, data being sent, or sound that was fed from the network; not with the wish at 1
 - staying in the dark: a lost link is joined again after 10, 30, 60, 120, 300, 600, 900 s
Log: BOOTWIFI lock: left the network, screen dark    BOOTWIFI lock: joined again N ms after the screen came on"""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(HERE))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
WIFI, STANDBY = A + 'IOS6LeoWiFiController.cpp', A + 'IOS6LeoStandby.h'
HEADER = 'leo_wifi_lock.h'


def after(path, at, add):
    return path, at, at + add


CABLE = 'extern "C" void ios6leo_sb_cable(bool known,uint32_t in){leoSbCable=known?(in?1U:0U):2U;}\n'
# (file, old text, new text)
EDITS = [
    after(STANDBY, CABLE, 'extern "C" uint32_t ios6leo_sb_cable_now(void){return leoSbCable;} /* 0 out, 1 in, 2 unknown */\n'),
    after(WIFI, '#include "leo_wifi_runtime.h"\n', '#include "leo_wifi_lock.h"\n'),
    after(WIFI, 'extern "C" int ios6leo_display_is_dark(void);\n',
          'extern "C" uint32_t ios6leo_sb_cable_now(void); /* IOS6LeoStandby.h */\n'
          'extern "C" void ios6leo_audio_engine_status(uint32_t out[8]);\n'),
    after(WIFI, ' leo_wifi_short shortLinks; /* leo_wifi_hold=1 */\n',
          ' leo_wifi_lock lockState;int lockOn; /* leo_wifi_lock=1; worker thread only */\n'),
    after(WIFI, '  bzero(&shortLinks,sizeof(shortLinks));\n', '  bzero(&lockState,sizeof(lockState));lockOn=0;\n'),
    after(WIFI, 'static uint32_t holdLines;shortLinks.link=0;\n',
          '  bool sound=false,away=false;uint64_t nextSound=0,litAt=0;static uint32_t lockLines;\n'
          '  leo_wifi_lock_begin(&lockState,now(this));\n'),
    (WIFI, '   if(takeRequests()&(LEO_WIFI_RUNTIME_PENDING_JOIN|',
     '   uint32_t asked=takeRequests();if(asked&(LEO_WIFI_RUNTIME_PENDING_JOIN|'),
    (WIFI, '   if(dark&&!nowDark){attempts=0;nextJoin=0;} ', '   if(dark&&!nowDark){attempts=0;nextJoin=0;litAt=now(this);} '),
    after(WIFI, '   dark=nowDark;\n',
          '   if(lockOn&&dark&&now(this)>=nextSound){ /* before backendLock: takes the sound engine\'s own lock */\n'
          '    uint32_t engine[8];ios6leo_audio_engine_status(engine);sound=(engine[0]&12U)!=0;nextSound=now(this)+1000000000ULL;\n'
          '   }\n'),
    after(WIFI, '   IOLockLock(backendLock);\n   (void)leo_wifi_session_snapshot(session,&stats,0);\n',
          '   if(lockOn&&!stats.fault){\n'
          '    leo_wifi_lock_in in={now(this),dark,leoWifiAlwaysWish!=0,ios6leo_sb_cable_now()==1U,sound,stats.link_up,stats.tx_completed,\n'
          '     joinEnabled,scanPhase||stats.hold||forceJoin||forceDisconnect,\n'
          '     asked&(LEO_WIFI_RUNTIME_PENDING_JOIN|LEO_WIFI_RUNTIME_PENDING_RECONNECT|LEO_WIFI_RUNTIME_PENDING_SCAN)};\n'
          '    if(leo_wifi_lock_step(&lockState,&in)){\n'
          '     result=leo_wifi_session_disconnect(session);shortLinks.link=0;away=true; /* our own leave is not a short link */\n'
          '     (void)leo_wifi_session_snapshot(session,&stats,0);\n'
          '     if(lockLines<100U){++lockLines;IOLog("BOOTWIFI lock: left the network, screen dark\\n");}\n'
          '    }\n'
          '   }\n'),
    (WIFI, '!stats.association&&now(this)>=nextJoin))){\n',
     '!stats.association&&now(this)>=nextJoin&&(!lockOn||leo_wifi_lock_may_join(&lockState))))){\n'),
    (WIFI, 'nextJoin=now(this)+(attempts<3?10000000000ULL:60000000000ULL);\n',
     'nextJoin=now(this)+(lockOn&&dark?leo_wifi_lock_pause(&lockState):attempts<3?10000000000ULL:60000000000ULL);\n'),
    after(WIFI, '   bool link=stats.link_up!=0;\n',
          '   if(link&&away){\n'
          '    away=false;if(!dark&&lockLines<100U){++lockLines;IOLog("BOOTWIFI lock: joined again %u ms after the screen came on\\n",(unsigned)((now(this)-litAt)/1000000ULL));}\n'
          '   }\n'),
    (WIFI, '   IOSleep(dark?(link?ios6leo_sb_wait(3,60):60):20);',
     '   IOSleep(dark?(link?ios6leo_sb_wait(3,60):lockState.left?250:60):20);'),
    after(WIFI, '  IOLockLock(runtimeLock);runtimeShared.worker=1;IOLockUnlock(runtimeLock);\n',
          '  (void)PE_parse_boot_argn("leo_wifi_lock",&lockOn,sizeof(lockOn));lockOn=lockOn==1;\n'
          '  int always=0;if(PE_parse_boot_argn("leo_wifi_always",&always,sizeof(always))&&always==1)leoWifiAlwaysWish=1;\n'
          '  leoWifiAlwaysReady=lockOn;\n'),
    (WIFI, '  if(retryWanted&&(scanPhase||woken||now(this)>=retryAt))joinEnabled=true;\n',
     '  /* In the dark only with a reason to stay joined; otherwise when the screen lights (woken). */\n'
     '  bool mayRetry=!lockOn||!nowDark||leo_wifi_lock_reason(&lockState,now(this),leoWifiAlwaysWish!=0,ios6leo_sb_cable_now()==1U,0);\n'
     '  if(retryWanted&&(scanPhase||woken||(mayRetry&&now(this)>=retryAt)))joinEnabled=true;\n'),
    (WIFI, '  IOLockLock(runtimeLock);runtimeShared.worker=0;', '  leoWifiAlwaysReady=0;IOLockLock(runtimeLock);runtimeShared.worker=0;'),
]


def build(undo, texts=None):
    texts, bad = dict(texts or {}), 0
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
    with open(os.path.join(HERE, HEADER), 'rb') as f:
        header = f.read()
    print('all places found;', len(texts), 'files would change,', HEADER, 'comes or goes')
    if args[:1] == ['out']:
        os.makedirs(args[1], exist_ok=True)
        for p, t in list(texts.items()) + [(HEADER, header)]:
            with open(os.path.join(args[1], os.path.basename(p)), 'wb') as f:
                f.write(t)
    elif args[:1] == ['write'] or undo:
        if os.path.exists(W + r'\out\BUILD.lock') and args[1:] != ['my-lock']:
            sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
        if not undo:
            with open(A + HEADER, 'wb') as f:
                f.write(header)
        for p, t in texts.items():
            with open(p, 'wb') as f:
                f.write(t)
        if undo and os.path.exists(A + HEADER):
            os.remove(A + HEADER)
        print('UNDONE' if undo else 'WRITTEN')


if __name__ == '__main__':
    main()
