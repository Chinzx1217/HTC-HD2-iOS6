"""apply.py check|write [my-lock]|undo [my-lock]   a card read that fails: the wait before the next try (20 ms, 3.1 s) without the disk lock, so that
everybody whose page is in RAM goes on meanwhile. The loop looks the page up again after the wait, as it does after waiting for room.
Nothing about writing changes. Only with the word leo_card_free=1. For the build after B27b."""
import os
import sys
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(H)) + r'\wheel')
import apply as a  # noqa: E402
a.H, a.NEW = H, []
P = a.A + 'IOS6LeoPersist.h'
a.MARK = (P, b'the lock is free while it waits')
a.EDITS = [(P, '   if(tries++<2U){IOSleep(tries==1U?20U:3100U);result=kIOReturnSuccess;continue;}\n',
            '   if(tries++<2U){                         /* leo_card_free=1: the lock is free while it waits; then everything is looked up again */\n'
            '    static int free=-1;if(free<0){int w=0;(void)PE_parse_boot_argn("leo_card_free",&w,sizeof(w));free=w==1?1:0;}\n'
            '    if(!free){IOSleep(tries==1U?20U:3100U);result=kIOReturnSuccess;continue;}\n'
            '    IOLockUnlock(mutex);IOSleep(tries==1U?20U:3100U);IOLockLock(mutex);\n'
            '    if(faulted){result=kIOReturnNotReady;break;}\n'
            '    result=kIOReturnSuccess;continue;\n   }\n')]
if __name__ == '__main__':
    a.main()