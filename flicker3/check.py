"""check.py SCRATCH-FOLDER [seconds]   undo round trip, phone compile, PC tests of flicker3. Writes only into SCRATCH-FOLDER.
The tests are show3\\test.py with the additions of flicker2\\check.py (real kernel code, invented panel and scaler), here also with
  an interrupt: raised by done & 0x20 & controller, delivered 10..60 us later (sometimes 2 ms: interrupts were masked), never while masked;
  a gap of 1 % of the refresh (about 0.17 ms) between done and the next start.
"In mid-refresh" counts addresses written while the invented panel reads. That it matters on the phone is a suspicion, not shown here."""
import ctypes
import importlib.util
import os
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x4000)
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
W, out = os.path.dirname(H), os.path.abspath(sys.argv[1])
assert not out.lower().startswith(W.lower())
spec = importlib.util.spec_from_file_location('mine', H + r'\apply.py')
mine = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mine)
show3 = mine.show3
X, A = show3.X, show3.A
new = mine.build()
back = mine.build(True, new)
assert all(open(f, 'rb').read() == t for f, t in back.items())
print('undo round trip: OK')
with open(H + r'\leo_late.h', 'rb') as i:
    new[mine.LATE] = i.read()
LOCAL = r'iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'


def tree(name, text):
    root = out + '\\' + name
    for f in [show3.PE, show3.PPP, show3.SHOW, X + r'\pexpert\arm\leo_mdp_ppp.h', mine.WATCH, mine.PANEL, mine.TIMER, A + r'\IOS6LeoShow3.h', show3.SER, mine.LATE]:
        if f == mine.LATE and f not in text:
            continue
        to = root + '\\' + (LOCAL + '\\' + os.path.basename(f) if f == show3.SER else os.path.relpath(f, X))
        os.makedirs(os.path.dirname(to), exist_ok=True)
        if f in text:
            t = text[f]
        else:
            with open(f, 'rb') as i:
                t = i.read()
        with open(to, 'wb') as o:
            o.write(t)
    return root


after, before = tree('after', new), tree('before', {})
E, R = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
defs = ('KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE '
        'ARM __arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO')
bad = 0
for f in (show3.PE, mine.TIMER, show3.SER):
    c = f.endswith('.c')
    here = r'pexpert\arm' if c else LOCAL
    O = R + (r'\pexpert\RELEASE' if c else r'\iokit\RELEASE')
    lang = ['-x', 'c', '-std=gnu99', '-DPEXPERT_KERNEL_PRIVATE'] if c else ['-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions']
    cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-c', '-o', out + '\\' + os.path.basename(f) + '.o'] + lang
    cmd += ['-fno-builtin', '-nostdinc', '-O2', '-mfpu=none', '-w', '-Werror=implicit-function-declaration'] + ['-D' + d for d in defs.split()]
    cmd += ['-I' + O, '-include', O + r'\meta_features.h', '-iquote', after + '\\' + here, '-iquote', X + '\\' + here]
    cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
    cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + (r'\pexpert' if c else r'\iokit'), '-idirafter', X + r'\osfmk\libsa', '-idirafter', X + r'\osfmk']
    r = subprocess.run(cmd + [after + '\\' + here + '\\' + os.path.basename(f)], capture_output=True, text=True, creationflags=0x4000 | 0x08000000)
    bad |= r.returncode
    print(os.path.basename(f), 'phone compile:', 'FAILED\n' + r.stderr[:3000] if r.returncode else 'OK', flush=True)
if bad:
    sys.exit('FAILED')

base = open(W + r'\show3\test.py', encoding='utf-8').read()
two = open(W + r'\flicker2\check.py', encoding='utf-8').read()
own = {'W': W}
exec(two[two.index('COMMON = ['):two.index("SMI_TEST = r'''")], own)     # the changes flicker2 makes to the test
GO = ' /* scaler stops, comes back;'
IRQ = [
    ('static uint64_t mach_absolute_time(){', 'static thread_local uint64_t virtualNow;static uint64_t mach_absolute_time(){if(virtualNow)return virtualNow;'),
    # interrupts that came before the mask are handled before it
    ('static boolean_t ml_set_interrupts_enabled(boolean_t on){boolean_t was=!depth;if(!on){if(!depth){cpu.lock();depth=1;}}',
     'static void pump();\nstatic boolean_t ml_set_interrupts_enabled(boolean_t on){boolean_t was=!depth;if(!on){if(!depth){pump();cpu.lock();depth=1;}}'),
    ('PERIOD*92/100', 'PERIOD*99/100'),
    ('static void advance(){\n uint64_t now=mach_absolute_time();\n', '''static bool vicOn,irqWaits,irqDead;static uint64_t irqAt;static unsigned irqSlow,irqCount;static bool level(){return vicOn&&!irqDead&&(status&reg[0x20]&(1U<<14));}
extern "C" void ios6leo_late_irq(void);extern "C" void Leo_mdp_irq(int on);
static void raise_irq(uint64_t t){if(!irqWaits&&level()){irqWaits=true;irqAt=t+(irqSlow&&rand()%irqSlow==0?2000000:10000+rand()%50000);}}
static bool deliver(){                                                  /* one processor: not while somebody has interrupts masked */
 if(depth||!cpu.try_lock())return false;
 irqWaits=false;if(level()){depth=1;uint64_t was=virtualNow;virtualNow=irqAt;vicOn=false;++irqCount;ios6leo_late_irq();virtualNow=was;depth=0;}
 cpu.unlock();return true;}
static void advance(){
 uint64_t now=mach_absolute_time();
'''),
    ('  if(next>now)return;\n', '''  if(irqWaits&&irqAt<=next&&irqAt<=now){if(deliver())continue;irqAt=now+1000;if(irqAt<=next)return;}
  if(next>now)return;
'''),
    ('else{if(!panelStops)status|=1U<<14;frameStarted=false;++frameNo;}', 'else{if(!panelStops)status|=1U<<14;frameStarted=false;++frameNo;raise_irq(done);}'),
    ('advance();reg[o]=v;\n if(o==0x28)status&=~v;\n', 'advance();reg[o]=v;\n if(o==0x28)status&=~v;\n if(o==0x20)raise_irq(mach_absolute_time());\n'),
    ('void IOBufferMemoryDescriptor::release(){}\n', '''static void pump(){if(virtualNow)return;std::lock_guard<std::recursive_mutex> g(hw);advance();}
extern "C" void Leo_mdp_irq(int on){std::lock_guard<std::recursive_mutex> g(hw);vicOn=on!=0;if(on)raise_irq(mach_absolute_time());}
void IOBufferMemoryDescriptor::release(){}
'''),
]
HEAD = [("panel = panel.replace('static vm_offset_t leo_mdp;', 'static int leo_mdp=1;')",
         "panel = panel.replace('static vm_offset_t leo_mdp;', 'static int leo_mdp=1;').replace('#include \"leo_late.h\"', '#include \"%s\"' % (T + r'\\pexpert\\arm\\leo_late.h').replace('\\\\', '/'))")]
LATE = r''' {uint32_t a[5],b[5];
#define PART(...) {ios6leo_panel_late(-1,a);__VA_ARGS__;ios6leo_panel_late(-1,b);for(int i=0;i<5;i++)b[i]-=a[i];printf("  waited %u, interrupt %u, thread %u, too late %u, stray %u\n",b[0],b[1],b[2],b[3],b[4]);fflush(stdout);CHECK(b[0]==b[1]+b[2]);}
 CHECK(!ios6leo_panel_late(-1,a));for(int i=0;i<5;i++)CHECK(!a[i]);CHECK(!irqCount);
 printf("off: nothing waited, no interrupt\n");
 CHECK(ios6leo_panel_late(1,0)==1);
 for(int m=0;m<2;m++){PART(run(m,5.0,0,s,true));CHECK(!b[0]);}
 printf("on, modes 0 and 1: as before\n");
 for(double draw:{5.0,14.0,26.0}){PART(run(2,draw,0,s,true));CHECK(b[0]>10&&b[1]>b[0]*3/4&&mid<=b[0]/10+3);}
 for(double draw:{5.0,14.0,26.0})PART(run(2,draw,3000000ULL,s,true));
 irqSlow=5;for(double draw:{5.0,14.0}){PART(run(2,draw,0,s*2,true));CHECK(b[3]>0);}irqSlow=0;
 printf("interrupt 2 ms late now and then: noticed, nothing lost\n");
 stalls=1;PART(run(2,5.0,0,s*2,true));PART(run(2,14.0,3000000ULL,s*2,true));stalls=0;
 printf("presenter held up at random: whole\n");
 irqDead=true;PART(run(2,14.0,0,s,true));CHECK(!b[1]&&b[2]>10);irqDead=false;
 printf("interrupt never comes: the thread does it, mode 2 goes on\n");
 {bool stop=false;std::thread sw([&]{for(int i=0;!stop;i++){ios6leo_panel_late(i&1,0);if(i%7==0)CHECK(ios6leo_out_smi(i%2)==0);IOSleep(rand()%50);}});
  PART(run(2,5.0,0,s*3,true));stop=true;sw.join();CHECK(!ios6leo_out_smi(0));}
 printf("late and smi switched while pictures come: whole, right order\n");
 ios6leo_panel_late(1,0);uint32_t k[15];CHECK(ios6leo_show3_cases(k)&&!k[8]&&!k[10]);CHECK(!leo_graphics_faulted);}
'''


def run(name, root, changes):
    t = base
    for a, b in [("T, out = H + r'\\out\\tree', H + r'\\out'", 'T, out = %r, %r' % (root, out + '\\' + name))] + own['COMMON'] + own['TIMING'] + own['NEW_CODE'] + changes:
        assert t.count(a) == 1, (name, t.count(a), a)
        t = t.replace(a, b)
    t = t.replace('GPU_ON', 'ios6leo_gpu_turns|=1U').replace('GPU_OFF', 'ios6leo_gpu_turns++').replace("print(r.stdout[-4000:], end='')", "print(r.stdout[-9000:], end='')")
    t = t.replace('c_void_p(-1), 0x40)', 'c_void_p(-1), 0x4000)').replace('creationflags=0x40 |', 'creationflags=0x4000 |')
    os.makedirs(out + '\\' + name, exist_ok=True)
    f = out + '\\' + name + r'\test.py'
    with open(f, 'w', encoding='utf-8', newline='\n') as o:
        o.write(t)
    print('---- test:', name, flush=True)
    r = subprocess.run([sys.executable, '-B', f] + sys.argv[2:3], creationflags=0x4000 | 0x08000000, capture_output=True, text=True)
    print(r.stdout + r.stderr[-3000:], flush=True)
    return r.returncode


fail = run('after', after, IRQ + HEAD + [(GO, LATE + GO)])
print('FAILED' if fail else 'CHECK DONE, ALL OK')
sys.exit(1 if fail else 0)
