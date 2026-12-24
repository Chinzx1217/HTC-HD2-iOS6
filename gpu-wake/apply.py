"""apply.py [write [my-lock] | undo [my-lock] | out DIR]   the GPU starts again when a finger lands. AFTER gpu-build.
The GPU is switched off after 30 s without a picture; the first picture after that waited about 85 ms for it.
Trial switch 64 of "gpu opt" (off after every start): the landing finger starts it, on a thread of its own, while iOS
still decides whether the finger moves. Only if a list was drawn since the last start: with the GPU desktop off it
happens once at most."""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
GL, TOUCH = A + r'\IOS6LeoGLDriver.cpp', A + r'\IOS7LeoHIDTouch.cpp'
EDITS = [
    (GL, 'enum { GL_TRY_FAST=32, GL_TRY_ALL=HD2GL_TRY_ALL|32,', 'enum { GL_TRY_FAST=32, GL_TRY_WAKE=64, GL_TRY_ALL=HD2GL_TRY_ALL|32|64,'),
    (GL, 'usage: gpu opt [0..63] (1 flushes, 2 waits, 4 caches, 8 hidden, 16 table, 32 build)\\n',
     'usage: gpu opt [0..127] (1 flushes, 2 waits, 4 caches, 8 hidden, 16 table, 32 build, 64 finger wakes)\\n'),
    (GL, 'static uint64_t glLastUse;static thread_call_t glIdleCall;',
     'static uint64_t glLastUse;static thread_call_t glIdleCall,glWakeCall;static uint32_t glDrawnAtWake;'),
    (GL, '\n/* ---- */\nclass IOS6LeoGLDriver:public IOService{', '''
/* a finger landed: see switch 64 */
static void gl_wake(thread_call_param_t,thread_call_param_t)
{
 IOLockLock(glLock);
 if(!glOn&&!glDead&&glDrawn!=glDrawnAtWake){glDrawnAtWake=glDrawn;(void)gl_power();}
 const char *why=glWhy;uint32_t at=glWhyAt;glWhy=0;
 IOLockUnlock(glLock);
 if(why)ios6leo_gl_failed(why,at);
}
extern "C" void ios6leo_gl_finger(void)
{
 if((hd2gl_try&GL_TRY_WAKE)&&glOffered&&!glOn&&!glDead&&glWakeCall)(void)thread_call_enter(glWakeCall);
}

/* ---- */
class IOS6LeoGLDriver:public IOService{'''),
    (GL, 'glIdleCall=thread_call_allocate(gl_idle,0);', 'glIdleCall=thread_call_allocate(gl_idle,0);glWakeCall=thread_call_allocate(gl_wake,0);'),
    (TOUCH, 'extern "C" unsigned ios6leo_input_count(void){return leoInputCount;}',
     'extern "C" unsigned ios6leo_input_count(void){return leoInputCount;}\nextern "C" void ios6leo_gl_finger(void); /* IOS6LeoGLDriver.cpp */'),
    (TOUCH, ' if(down&&!previousDown)++leoInputCount;', ' if(down&&!previousDown){++leoInputCount;ios6leo_gl_finger();}'),
]


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else 'check'
    if mode not in ('check', 'write', 'undo', 'out') or (mode == 'out' and len(sys.argv) != 3):
        sys.exit(__doc__)
    text = {}
    for f in (GL, TOUCH):
        with open(f, encoding='utf-8', newline='') as i:
            text[f] = i.read()
    for f, a, b in (reversed(EDITS) if mode == 'undo' else EDITS):
        if mode == 'undo':
            a, b = b, a
        for end in ('\r\n', '\n'):                                               # both kinds of line ends occur
            if text[f].count(a.replace('\n', end)):
                break
        a, b = a.replace('\n', end), b.replace('\n', end)
        if text[f].count(a) != 1:
            sys.exit('NOTHING WRITTEN: %d times in %s: %r' % (text[f].count(a), f, a[:90]))
        text[f] = text[f].replace(a, b)
    print('2 files, all places found')
    if mode == 'check':
        return
    if mode == 'out':
        text = {os.path.join(sys.argv[2], os.path.basename(f)): t for f, t in text.items()}
    elif os.path.exists(W + r'\out\BUILD.lock') and sys.argv[2:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock is there')
    for f in text:
        with open(f, 'w', encoding='utf-8', newline='') as o:
            o.write(text[f])
    print({'write': 'WRITTEN', 'undo': 'UNDONE', 'out': 'copy written'}[mode])


main()
