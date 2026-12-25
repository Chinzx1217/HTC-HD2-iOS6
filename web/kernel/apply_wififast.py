"""apply_wififast.py [write [my-lock] | undo [my-lock] | out DIR]   Wi-Fi: no lost frames, short waits. Without a word: check only.
Boot argument leo_wifi_fast, default 0 = as before:
  1  room for 32 received frames instead of 4 (the worker reads up to 8 per pass, the rest was thrown away);
     1 to 2 ms between two passes while data moves instead of 20 ms;
     the wait after a register write is a short loop: "1 us" on the 32768 Hz clock was up to 31 us, some 70 times per full frame
  2  the same, and the worker runs at priority 48 (apps 47, was 31) once the radio is up, and from the second start of the radio on
  3  as 2 but with the old long waits (should the radio not start with 1 or 2)
Always: counters, shown by the monitor command `wifi` (last line). Nothing else changes with 0.
Refuses while out\\BUILD.lock exists (`my-lock` = it is yours) and when a place is not exactly as expected."""
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(HERE))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
H, C, WIFI, USB = A + 'leo_wifi_sdio.h', A + 'leo_wifi_sdio.c', A + 'IOS6LeoWiFiController.cpp', A + 'IOS6LeoUSBSerial.cpp'

# (file, old text, new text)
EDITS = [
    (H, ' uint32_t poll_bound;\n};\n',
     ' uint32_t poll_bound;\n'
     ' uint32_t short_wait; /* 1: delay_us(cookie,0) waits longer than 3 clocks of 25 MHz without a clock; used after register writes */\n};\n'),
    (H, '#define LEO_WIFI_SESSION_QUEUE 4U\n',
     '#define LEO_WIFI_SESSION_QUEUE 4U\n#define LEO_WIFI_SESSION_RX 32U /* received frames, leo_wifi_fast=1, 2, 3; else LEO_WIFI_SESSION_QUEUE */\n'),
    (H, 'void leo_wifi_session_hold(struct leo_wifi_session *,int);\n',
     'void leo_wifi_session_hold(struct leo_wifi_session *,int);\nvoid leo_wifi_session_fast(struct leo_wifi_session *,int);\n'),
    (C, 'p->io->write(p->io->cookie,off,v);return p->io->delay_us(p->io->cookie,p->write_delay_us)?0:-11;}\n',
     'p->io->write(p->io->cookie,off,v);\n'
     ' return p->io->delay_us(p->io->cookie,p->io->short_wait&&p->write_delay_us==1U?0U:p->write_delay_us)?0:-11;}\n'),
    (C, '  if(budget(p)){e=-16;break;}\n  status=rd(p,0x34);',
     '  /* the clock is slow to read: while words flow, look at it every 64 bytes */\n'
     '  if((!p->io->short_wait||n||!(done&63U))&&budget(p)){e=-16;break;}\n  status=rd(p,0x34);'),
    (C, ' struct ethernet_slot tx[LEO_WIFI_SESSION_QUEUE],rx[LEO_WIFI_SESSION_QUEUE];\n',
     ' uint32_t rx_limit;struct ethernet_slot tx[LEO_WIFI_SESSION_QUEUE],rx[LEO_WIFI_SESSION_RX];\n'),
    (C, 's->magic=SESSION_MAGIC;s->io=*io;\n', 's->magic=SESSION_MAGIC;s->io=*io;s->rx_limit=LEO_WIFI_SESSION_QUEUE;\n'),
    (C, 's->rx_head=(s->rx_head+1U)%LEO_WIFI_SESSION_QUEUE;', 's->rx_head=(s->rx_head+1U)%LEO_WIFI_SESSION_RX;'),
    (C, 's->stats.rx_queued==LEO_WIFI_SESSION_QUEUE)', 's->stats.rx_queued>=s->rx_limit)'),
    (C, 'slot=(s->rx_head+s->stats.rx_queued)%LEO_WIFI_SESSION_QUEUE;', 'slot=(s->rx_head+s->stats.rx_queued)%LEO_WIFI_SESSION_RX;'),
    (C, 'void leo_wifi_session_hold(struct leo_wifi_session *s,int on){if(session_valid(s))s->hold_on=on==1;}\n',
     'void leo_wifi_session_hold(struct leo_wifi_session *s,int on){if(session_valid(s))s->hold_on=on==1;}\n'
     'void leo_wifi_session_fast(struct leo_wifi_session *s,int on){if(session_valid(s))s->rx_limit=on?LEO_WIFI_SESSION_RX:LEO_WIFI_SESSION_QUEUE;}\n'),

    (WIFI, 'volatile int leoWifiAlwaysWish=0,leoWifiAlwaysReady=0;\n}\n',
     'volatile int leoWifiAlwaysWish=0,leoWifiAlwaysReady=0;\n'
     '/* Monitor command `wifi`: leo_wifi_fast, frames in, KiB in, frames thrown away, frames out, ms spent in the radio\'s data loop, passes. */\n'
     'volatile uint32_t ios6leo_wifi_flow[7];\n}\n'),
    (WIFI, ' static int delay(void *p,uint32_t us){\n',
     ' /* This thread: 31 = as made, 48 = just above the apps (47). The kernel task has 81 (BASEPRI_KERNEL). */\n'
     ' static void setPriority(int priority){\n'
     '  thread_precedence_policy_data_t policy={priority-81};\n'
     '  (void)thread_policy_set(current_thread(),THREAD_PRECEDENCE_POLICY,(thread_policy_t)&policy,THREAD_PRECEDENCE_POLICY_COUNT);\n'
     ' }\n'
     ' static int delay(void *p,uint32_t us){\n'
     '  if(!us){ /* short_wait: at least 1500 processor clocks, 1.5 us at 998 MHz; 0.12 us are needed */\n'
     '   uint32_t left=1500U;__asm__ __volatile__("1: subs %0,%0,#1\\n bne 1b":"+r"(left)::"cc");return 1;\n'
     '  }\n'),
    (WIFI, '  leo_wifi_io io={this,read,write,now,delay,rpc,shutdown,gate,irq,3000000U};\n',
     '  int fast=0;(void)PE_parse_boot_argn("leo_wifi_fast",&fast,sizeof(fast));if(fast<0||fast>3)fast=0;\n'
     '  ios6leo_wifi_flow[0]=(uint32_t)fast;\n'
     '  leo_wifi_io io={this,read,write,now,delay,rpc,shutdown,gate,irq,3000000U,fast==1||fast==2?1U:0U};\n'
     '  if(fast>=2&&retryCount)setPriority(48); /* the first start does not take time from the rest of the boot */\n'),
    (WIFI, '  if(!result)leo_wifi_session_hold(session,holdLink);\n',
     '  if(!result){leo_wifi_session_hold(session,holdLink);leo_wifi_session_fast(session,fast);}\n'),
    (WIFI, '  uint64_t nextJoin=0;unsigned attempts=0;bool lastLink=false;\n',
     '  if(fast>=2)setPriority(48);\n'
     '  uint64_t nextJoin=0;unsigned attempts=0;bool lastLink=false;\n'
     '  uint64_t movingUntil=0,pollNs=0;uint32_t sentSeen=0,rxSeen=0,txSeen=0,dropSeen=0,flowBytes=0;\n'),
    (WIFI, '   if(!stats.fault)result=leo_wifi_session_poll(session,8,1000000U);\n',
     '   int polled=0;\n'
     '   if(!stats.fault){uint64_t before=now(this);polled=result=leo_wifi_session_poll(session,8,1000000U);pollNs+=now(this)-before;}\n'),
    (WIFI, '   for(unsigned n=0;n<LEO_WIFI_SESSION_QUEUE;n++){\n',
     '   ios6leo_wifi_flow[1]+=stats.rx_received-rxSeen;rxSeen=stats.rx_received;ios6leo_wifi_flow[3]+=stats.dropped-dropSeen;dropSeen=stats.dropped;\n'
     '   ios6leo_wifi_flow[4]+=stats.tx_completed-txSeen;txSeen=stats.tx_completed;++ios6leo_wifi_flow[6];\n'
     '   if(pollNs>=1000000ULL){ios6leo_wifi_flow[5]+=(uint32_t)(pollNs/1000000ULL);pollNs%=1000000ULL;}\n'
     '   for(unsigned n=0;n<(fast?LEO_WIFI_SESSION_RX:LEO_WIFI_SESSION_QUEUE);n++){\n'),
    (WIFI, '    (void)leo_wifi_network_receive_ethernet(network,receiveFrame,bytes);\n',
     '    flowBytes+=bytes;(void)leo_wifi_network_receive_ethernet(network,receiveFrame,bytes);\n'),
    (WIFI, '   leo_wifi_network_tx_ready(network);\n   IOSleep(dark?',
     '   ios6leo_wifi_flow[2]+=flowBytes>>10;flowBytes&=1023U;\n'
     '   leo_wifi_network_tx_ready(network);\n'
     '   /* leo_wifi_fast: we sent something in the last 0.3 s, so answers are on their way */\n'
     '   if(stats.tx_completed!=sentSeen){sentSeen=stats.tx_completed;movingUntil=now(this)+300000000ULL;}\n'
     '   if(fast&&link&&(polled>=8||(!dark&&now(this)<movingUntil))){IOSleep(polled>=8?1:2);continue;}\n'
     '   IOSleep(dark?'),

    (USB, 'static void wifi_status(void)\n{\n', 'extern "C" volatile uint32_t ios6leo_wifi_flow[7]; /* IOS6LeoWiFiController.cpp */\nstatic void wifi_status(void)\n{\n'),
    (USB, ' usb_printf(" scan %s generation=%u networks=%u result=%d\\n",s.scanning?"running":"idle",(unsigned)s.scan_generation,(unsigned)s.scan_count,(int)s.scan_result);\n',
     ' usb_printf(" scan %s generation=%u networks=%u result=%d\\n",s.scanning?"running":"idle",(unsigned)s.scan_generation,(unsigned)s.scan_count,(int)s.scan_result);\n'
     ' volatile uint32_t *f=ios6leo_wifi_flow;\n'
     ' usb_printf(" data fast=%u in=%u frames %u KiB lost=%u out=%u busy=%u ms passes=%u uptime=%u ms\\n",\n'
     '  (unsigned)f[0],(unsigned)f[1],(unsigned)f[2],(unsigned)f[3],(unsigned)f[4],(unsigned)f[5],(unsigned)f[6],(unsigned)uptime_ms());\n'),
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
            print('NO SINGLE MATCH', os.path.basename(path), t.count(a), repr(old[:90]))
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
    print('all places found;', len(texts), 'files,', len(EDITS), 'places')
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
