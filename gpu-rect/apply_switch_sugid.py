"""After apply_switch_insert.py: dyld drops DYLD_ variables when issetugid() is not 0 (Sandbox sets P_SUGID at exec), so issetugid()
answers 0 for the one backboardd that "gpu ios" started. P_SUGID itself stays set.
usage: apply_switch_sugid.py            check only
       apply_switch_sugid.py write      refuses while out\\BUILD.lock is there
       apply_switch_sugid.py write my-lock"""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
X = os.path.join(W, 'xnu-hd2', 'xnu')
SWITCH = ('/* ---- the driver and the engine */\n',
          '''/* for issetugid(): dyld shall keep the variable for the backboardd that the switch started, and for nothing else */
extern "C" int ios6leo_gl_owns(int pid)
{
 return lock&&state>=STARTED&&pid&&pid==runPid;
}

/* ---- the driver and the engine */
''')
PROT = ('''		if (*retval && leo_back_owns(p->p_pid))
			*retval = 0;
''', '''		extern int ios6leo_gl_owns(int pid);	/* IOS6LeoGLSwitch.cpp, "gpu ios on" only */
		if (*retval && (leo_back_owns(p->p_pid) || ios6leo_gl_owns(p->p_pid)))
			*retval = 0;
''')
FILES = [(os.path.join(W, 'gpu-gl', 'kernel', 'IOS6LeoGLSwitch.cpp'), SWITCH),
         (os.path.join(X, 'iokit', 'Drivers', 'KernelBuiltIn', 'ARM', 'AppleARMPlatform', 'IOS6LeoGLSwitch.cpp'), SWITCH),
         (os.path.join(X, 'bsd', 'kern', 'kern_prot.c'), PROT)]
done = []
for p, (a, b) in FILES:
    raw = open(p, encoding='latin-1', newline='').read()
    t = raw.replace('\r\n', '\n')
    if 'ios6leo_gl_owns' in t:
        print('there already:', p)
        continue
    if t.count(a) != 1:
        sys.exit('%s: %d times: %r' % (p, t.count(a), a[:60]))
    t = t.replace(a, b)
    done.append((p, t.replace('\n', '\r\n') if '\r\n' in raw else t))
print('%d files to change, all places found' % len(done))
if sys.argv[1:2] == ['write']:
    if os.path.exists(os.path.join(W, 'out', 'BUILD.lock')) and sys.argv[2:] != ['my-lock']:
        sys.exit('BUILD.lock is there: nothing written')
    for p, t in done:
        open(p, 'w', encoding='latin-1', newline='').write(t)
    print('written')
