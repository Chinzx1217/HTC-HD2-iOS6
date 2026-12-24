"""IOS6LeoGLSwitch.cpp: launchd does not give backboardd the variables of its plist, so CA_ENABLE_OGL=1 is added instead of changed.
usage: apply_switch_env.py            check only
       apply_switch_env.py write      gpu-gl\\kernel and the kernel tree; refuses while out\\BUILD.lock is there
       apply_switch_env.py write my-lock"""
import os
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
FILES = [os.path.join(W, 'gpu-gl', 'kernel', 'IOS6LeoGLSwitch.cpp'),
         os.path.join(W, 'xnu-hd2', 'xnu', 'iokit', 'Drivers', 'KernelBuiltIn', 'ARM', 'AppleARMPlatform', 'IOS6LeoGLSwitch.cpp')]
EDITS = [
    (''' * launchd starts backboardd with CA_ENABLE_OGL=0, so QuartzCore uses Apple's software renderer. Nothing on the card changes that.
 * When the switch is on, the next start of /usr/libexec/backboardd gets CA_ENABLE_OGL=1 and HD2_GL=gpu instead (kern_exec.c asks
''', ''' * GLEngine offers nothing without HD2_GL in the environment, so QuartzCore uses Apple's software renderer. (backboardd's plist has
 * CA_ENABLE_OGL=0, but launchd does not hand it over: read from the memory of a running system, 24 Dec 2026.)
 * When the switch is on, the next start of /usr/libexec/backboardd gets HD2_GL=gpu and CA_ENABLE_OGL=1 (kern_exec.c asks
'''),
    ('''  bool found=false;
  for(char *s=env;s<end;s+=strlen(s)+1)if(!strncmp(s,name,n)&&s[n]=='0'&&!s[n+1]){s[n]='1';found=true;}
  if(!found)back("CA_ENABLE_OGL=0 is not among backboardd's variables",0,0,false);
  else{
   state=STARTED;runPid=pid;started=mach_absolute_time();pictures=worst=0;later(FIRST_SECONDS*1000U);
   IOLog("IOS6LEO GL SWITCH backboardd %d starts with %s\\n",pid,variable[0]);
  }
''', '''  for(char *s=env;s<end;s+=strlen(s)+1)if(!strncmp(s,name,n)&&s[n]=='0'&&!s[n+1])s[n]='1';        /* the first of two would win */
  state=STARTED;runPid=pid;started=mach_absolute_time();pictures=worst=0;later(FIRST_SECONDS*1000U);
  IOLog("IOS6LEO GL SWITCH backboardd %d starts with %s %s %s\\n",pid,variable[0],variable[1],variable[2]);
'''),
    (''' if(trace)snprintf(variable[1],sizeof(variable[1]),"HD2_GL_INCOMPLETE=yes");
 if(broken>1)snprintf(variable[1],sizeof(variable[1]),"HD2_GL_BREAK=%s",breaks[broken-1]);
''', ''' snprintf(variable[1],sizeof(variable[1]),"CA_ENABLE_OGL=1");       /* no gaps: ios6leo_gl_env ends at the first empty one */
 if(trace)snprintf(variable[2],sizeof(variable[2]),"HD2_GL_INCOMPLETE=yes");
 if(broken>1)snprintf(variable[2],sizeof(variable[2]),"HD2_GL_BREAK=%s",breaks[broken-1]);
'''),
]
done = []
for p in FILES:
    raw = open(p, encoding='utf-8', newline='').read()
    t = raw.replace('\r\n', '\n')
    if EDITS[1][1] in t:
        print('there already:', p)
        continue
    for a, b in EDITS:
        if t.count(a) != 1:
            sys.exit('%s: %d times: %r' % (p, t.count(a), a[:60]))
        t = t.replace(a, b)
    done.append((p, t.replace('\n', '\r\n') if '\r\n' in raw else t))
print('%d files to change, all places found' % len(done))
if sys.argv[1:2] == ['write']:
    if os.path.exists(os.path.join(W, 'out', 'BUILD.lock')) and sys.argv[2:] != ['my-lock']:
        sys.exit('BUILD.lock is there: nothing written')
    for p, t in done:
        open(p, 'w', encoding='utf-8', newline='').write(t)
    print('written')
