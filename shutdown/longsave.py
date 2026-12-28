"""longsave.py [write | undo]   (no word = look only)   switching off waits for the saving as long as it goes on.
Until B24: 40 s, then power off, whatever was left. The storage stays whole (the last commit counts), but everything since that commit was lost;
RAM holds up to 2048 pages = 8 MiB = about 110 s at the 75 KiB/s measured on the phone. Now: off only after 40 s without one sector
written; the 90 s watch waits the same way, 10 minutes at most in all."""
import os
import sys
X = os.path.dirname(os.path.dirname(os.path.abspath(__file__))) + r'\xnu-hd2\xnu' + '\\'
FILES = {
    r'iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform\IOS6LeoPersist.h': [
        ('/* Switching off: everything the file system has written goes onto the card. */\n',
         '/* Switching off: everything the file system has written goes onto the card. It\n * takes as long as it takes; given up only after 40 s without a sector written. */\n'
         'extern "C" volatile unsigned int leo_card_writes;\n'),
        ('UInt64 begin=mach_absolute_time();uint32_t left;AbsoluteTime deadline;\n clock_interval_to_deadline(40,kSecondScale,&deadline);\n',
         'UInt64 begin=mach_absolute_time(),moved=begin;uint32_t left,changes,writes=leo_card_writes;\n'),
        (' while(s->flush&&IOLockSleepDeadline(mutex,&s->done,deadline,THREAD_UNINT)!=THREAD_TIMED_OUT){}\n left=s->p.open_pages+s->p.sealed_pages;IOLockUnlock(mutex);\n',
         ' while(s->flush){\n  AbsoluteTime deadline;clock_interval_to_deadline(1,kSecondScale,&deadline);\n'
         '  (void)IOLockSleepDeadline(mutex,&s->done,deadline,THREAD_UNINT);\n'
         '  const UInt64 now=mach_absolute_time();const uint32_t n=leo_card_writes;\n'
         '  if(n!=writes){writes=n;moved=now;}else if(now-moved>=40U*PERSIST_SECOND)break;\n }\n'
         ' left=s->p.open_pages+s->p.sealed_pages;changes=s->p.change_count;IOLockUnlock(mutex);\n'),
        ('pages not kept=%u\\n",(unsigned)((mach_absolute_time()-begin)/1000000ULL),(unsigned)left);',
         'pages not kept=%u, not committed=%u\\n",(unsigned)((mach_absolute_time()-begin)/1000000ULL),(unsigned)left,(unsigned)changes);')],
    r'bsd\kern\kern_shutdown.c': [
        ('enum { LEO_SHUT_LIMIT = 90 };				/* seconds: everything below is bounded to less */\n',
         'extern volatile unsigned int leo_card_writes;\nenum { LEO_SHUT_LIMIT = 90, LEO_SHUT_MOST = 600 };	/* seconds; past the first only while the card is being written */\n'
         'static thread_call_t leo_shut_call;\n'),
        ('leo_shut_late(thread_call_param_t reboot, __unused thread_call_param_t p)\n{\n	if (ios6leo_halting)\n		return;		/* there already; the modem may refuse while it charges */\n	printf("LEOSHUT %u s and still not off, last step done: %s; off now\\n", (unsigned)LEO_SHUT_LIMIT, leo_shut_at);\n',
         'leo_shut_late(thread_call_param_t reboot, __unused thread_call_param_t p)\n{\n	static unsigned int seen;\n	unsigned int writes = leo_card_writes, first = !seen;\n'
         '	unsigned int passed = (unsigned int)((mach_absolute_time() - leo_shut_begin) / 1000000000ULL);\n	uint64_t when;\n\n	if (ios6leo_halting)\n		return;		/* there already; the modem may refuse while it charges */\n'
         '	if ((first || writes + 1U != seen) && passed < LEO_SHUT_MOST) {	/* saving goes on: look again */\n		seen = writes + 1U;\n		clock_interval_to_deadline(first ? 20 : 45, NSEC_PER_SEC, &when);\n		thread_call_enter_delayed(leo_shut_call, when);\n		return;\n	}\n'
         '	printf("LEOSHUT %u s and still not off, last step done: %s; off now\\n", passed, leo_shut_at);\n'),
        ('	static thread_call_t late;\n	uint64_t when;\n', '	thread_call_t late;\n	uint64_t when;\n'),
        ('(thread_call_param_t)1);\n	if (late) {', '(thread_call_param_t)1);\n	leo_shut_call = late;\n	if (late) {')],
}
word = sys.argv[1] if sys.argv[1:] else ''
if word not in ('', 'write', 'undo'):
    sys.exit(__doc__)
out, n = [], 0
for name, edits in FILES.items():
    raw = open(X + name, 'rb').read()
    t = raw.decode('latin1').replace('\r\n', '\n')
    for old, new in reversed(edits) if word == 'undo' else edits:
        a, b = (new, old) if word == 'undo' else (old, new)
        if t.count(a) != 1 or (word != 'undo' and new in t):
            sys.exit('NOTHING WRITTEN: %s: found %d times: %.80r' % (name, t.count(a), a))
        t = t.replace(a, b)
        n += 1
    out.append((X + name, (t.replace('\n', '\r\n') if b'\r\n' in raw else t).encode('latin1')))
print('all %d places found' % n)
if word:
    for name, data in out:
        open(name, 'wb').write(data)
    print('WRITTEN' if word == 'write' else 'UNDONE')
