"""check.py SCRATCH-FOLDER [seconds]   undo round trip, phone compile of the changed files, then PC tests. Writes only into SCRATCH-FOLDER.
The tests are show3\\test.py (real kernel code, invented panel and scaler) with these additions:
  period 16.92 ms (HTC's timing for this panel: 514 x 809 clocks at 24.576 MHz), a presenter thread that is held up at random,
  outputs in SMI switched while pictures come, bad SMI memory, and a MODEL of the shared memory: the panel starves when scaler and GPU both
  work in ordinary memory while it reads there too. That rule is an assumption. It shows what the change moves, not what the phone does."""
import ctypes
import importlib.util
import os
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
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
LOCAL = r'iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'


def tree(name, text):
    """the files the test reads, in the layout of the tree"""
    root = out + '\\' + name
    files = [show3.PE, show3.PPP, show3.SHOW, mine.JOB, mine.WATCH, mine.PANEL, mine.THREE, mine.GPU, show3.SER]
    for f in files:
        to = root + '\\' + (LOCAL + '\\' + os.path.basename(f) if f == show3.SER else os.path.relpath(f, X))
        os.makedirs(os.path.dirname(to), exist_ok=True)
        with open(f, 'rb') as i:
            t = text.get(f) or i.read()
        with open(to, 'wb') as o:
            o.write(t)
    return root


after, before = tree('after', new), tree('before', {})
E, R = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
defs = ('KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE '
        'ARM __arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO')
bad = 0
for f in (show3.PE, show3.PPP, show3.SHOW, mine.GPU, show3.SER):
    c = f.endswith('.c')
    here = r'pexpert\arm' if c else LOCAL
    O = R + (r'\pexpert\RELEASE' if c else r'\iokit\RELEASE')
    lang = ['-x', 'c', '-std=gnu99', '-DPEXPERT_KERNEL_PRIVATE'] if c else ['-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions']
    cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-c', '-o', out + '\\' + os.path.basename(f) + '.o'] + lang
    cmd += ['-fno-builtin', '-nostdinc', '-O2', '-mfpu=none', '-w', '-Werror=implicit-function-declaration'] + ['-D' + d for d in defs.split()]
    cmd += ['-I' + O, '-include', O + r'\meta_features.h', '-iquote', after + '\\' + here, '-iquote', X + '\\' + here]
    cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
    cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + (r'\pexpert' if c else r'\iokit'), '-idirafter', X + r'\osfmk\libsa', '-idirafter', X + r'\osfmk']
    r = subprocess.run(cmd + [after + '\\' + here + '\\' + os.path.basename(f)], capture_output=True, text=True, creationflags=0x40 | 0x08000000)
    bad |= r.returncode
    print(os.path.basename(f), 'phone compile:', 'FAILED\n' + r.stderr[:3000] if r.returncode else 'OK', flush=True)
if bad:
    sys.exit('FAILED')

base = open(W + r'\show3\test.py', encoding='utf-8').read()
GO = ' /* scaler stops, comes back;'
COMMON = [
    ("H = os.path.dirname(os.path.abspath(__file__))", 'H = %r' % (W + r'\show3')),
    ("(H + r'\\IOS6LeoShow3.h')", "(A + r'\\IOS6LeoShow3.h')"),
    ('static const uint64_t PERIOD=16667000ULL;', 'static const uint64_t PERIOD=16920000ULL;'),
    # the presenter thread is held up at random, up to 40 ms
    ('static void IOSleep(unsigned ms){Sleep(ms);}\n', '''static volatile int stalls;static thread_local bool presenter;
static void IOSleep(unsigned ms){Sleep(presenter&&stalls&&rand()%40==0?ms+rand()%40:ms);}
'''),
    ('{std::thread(f,a,0).detach();*t=0;return 0;}', '{std::thread([=]{presenter=true;srand(5);f(a,0);}).detach();*t=0;return 0;}'),
    # the model of the memory
    ('static uint32_t scanned; ', 'static uint32_t starved,mid,kicks;static volatile bool drawing;\nstatic uint32_t scanned; '),
    ('static unsigned leo_read(unsigned o){std::lock_guard<std::recursive_mutex> g(hw);advance();',
     '''static void bus(){if(busy&&drawing&&frameStarted&&scanned>=0x12000000U&&busyDst>=0x12000000U&&busyRoi!=(16U<<16|16U)){status|=1U<<16;++starved;}}
static unsigned leo_read(unsigned o){std::lock_guard<std::recursive_mutex> g(hw);advance();bus();'''),
    (' if(o==0x90008)writes.push_back({mach_absolute_time(),v});\n', ' if(o==0x90008){writes.push_back({mach_absolute_time(),v});if(watchPictures){++kicks;mid+=frameStarted;}}\n'),
    ('torn=lost=order=seenPictures=0;', 'torn=lost=order=seenPictures=starved=mid=kicks=0;'),
    ('  while(mach_absolute_time()-t<wait*1e6)IOSleep(1);\n', '  drawing=true;GPU_ON;while(mach_absolute_time()-t<wait*0.6e6)IOSleep(1);GPU_OFF;drawing=false;\n  while(mach_absolute_time()-t<wait*1e6)IOSleep(1);\n'),
    (', not seen %u, wrong order %u\\n",mode,drawMs,late/1e6,n,took/n,torn,lost,order);',
     ', not seen %u, wrong order %u, address written in mid-refresh %u of %u, model: starved %s\\n",mode,drawMs,late/1e6,n,took/n,torn,lost,order,mid,kicks,starved?"YES":"no");'),
]
# A full PC can stop a thread of Idle priority for seconds: the test program itself (it mostly sleeps) runs Below Normal, and a wait that is
# too long says whether the presenter came back (PC) or never did (a real hang). Only the hang is a failure.
COMMON += [
    ('creationflags=0x08000000, timeout=170', 'creationflags=0x08004000, timeout=500'),
    ('static void idle(){int n=0;while(asyncBusy){IOSleep(1);CHECK(++n<3000);}}', '''static void idle(){uint64_t t=mach_absolute_time();bool said=false;while(asyncBusy){IOSleep(1);uint64_t ms=(mach_absolute_time()-t)/1000000ULL;
 if(ms>=3000&&!said){said=true;printf("SLOW: on its way for 3 s: slots %u %u, awaited %u, given %u shown %u, last look at the panel %u ms ago\\n",slots[0].state,slots[1].state,leo_refresh_pending,asyncGiven,asyncShown,leo_watch_us(leo_watch_look)/1000);fflush(stdout);}
 CHECK(ms<60000);}
 if(said){printf("SLOW: over after %u ms\\n",(unsigned)((mach_absolute_time()-t)/1000000ULL));fflush(stdout);}}'''),
]
TIMING = [('CHECK(late?lost<5:!lost);', 'CHECK(late||stalls?lost<9:!lost);')]
NEW_CODE = [
    ("(H + r'\\leo_show3_watch.h')", "(T + r'\\pexpert\\arm\\leo_show3_watch.h')"),
    ("(H + r'\\leo_show3_panel.h')", "(T + r'\\pexpert\\arm\\leo_show3_panel.h')"),
    ('static int show3Arg=1;\n', '''static int show3Arg=1;extern "C" {volatile uint32_t ios6leo_gpu_turns;}
static uintptr_t ml_io_map(uint32_t pa,uint32_t size);
'''),
    ('static uint32_t nextPa=0x14000000U;', '''static bool smiBad;static uintptr_t ml_io_map(uint32_t pa,uint32_t size){
 CHECK(size==1536000U&&pa>=0x02500000U&&pa+size<=0x02b00000U);static uint8_t *once;
 uint8_t *p=smiBad&&once?once:(uint8_t*)calloc(1,size);once=p;std::lock_guard<std::recursive_mutex> g(hw);memoryAt[pa]=p;return (uintptr_t)p;}
static uint32_t nextPa=0x14000000U;'''),
]
SMI_TEST = r''' {uint32_t k[15];CHECK(ios6leo_show3_cases(k));LeoPPPJob j;unsigned good=0;
 for(uint64_t pa=0;pa<0x12000000ULL;pa+=4096)good+=leo_ppp_job(&j,0x14000000U,614400,(uint32_t)pa,1536000,320,480,480,800,0x42475241U);
 CHECK(good==3);CHECK(!leo_ppp_job(&j,0x14000000U,614400,0x02500000U,1540096,320,480,480,800,0x42475241U));CHECK(!leo_ppp_job(&j,0x02500000U,614400,0x15000000U,1536000,320,480,480,800,0x42475241U));
 printf("scaler: exactly 3 new destinations below 0x12000000, no new source\n");
 if(smiBad){calm();CHECK(!ios6leo_async_present(2));picture();CHECK(ios6leo_out_smi(1)==-4);CHECK(ios6leo_out_smi(1)==-4);CHECK(!(ios6leo_out_smi(-1)&2));run(2,14.0,0,s,true);CHECK(!ios6leo_out_smi(0));
  printf("bad SMI memory: refused, mode 2 goes on in ordinary memory\nALL OK\n");fflush(stdout);_exit(0);}
 CHECK(!ios6leo_async_present(0));CHECK(!ios6leo_out_smi(1));CHECK(ios6leo_out_smi(-1)==1);                 /* wanted, but mode 0 stays as it was */
 run(0,14.0,0,s,true);CHECK(scratchPA[0]>=0x12000000U);
 for(double draw:{5.0,14.0,26.0}){run(2,draw,0,s,true);CHECK(ios6leo_out_smi(-1)==3&&!starved&&scanned<0x03000000U);}
 for(double draw:{5.0,14.0,26.0})run(2,draw,3000000ULL,s,true);
 run(1,14.0,0,s,true);CHECK(ios6leo_out_smi(-1)==1);
 CHECK(!ios6leo_async_present(2));{bool stop=false;std::thread sw([&]{for(int i=0;!stop;i++){CHECK(!ios6leo_out_smi(i&1));IOSleep(rand()%60);}});
  run(2,5.0,0,s*3,true);run(2,14.0,0,s*3,true);stop=true;sw.join();}
 printf("SMI switched while pictures come: whole, none lost, right order\n");
 stalls=1;for(int smi=0;smi<2;smi++){CHECK(!ios6leo_out_smi(smi));run(2,5.0,0,s*2,true);run(2,14.0,3000000ULL,s*2,true);}stalls=0;
 printf("presenter held up at random: never into a shown output\n");
 CHECK(ios6leo_show3_cases(k));printf("cases:");for(int i=0;i<12;i++)printf(" %u",k[i]);printf("\n");CHECK(!k[8]&&!k[10]);CHECK(k[2]+k[3]==k[4]+k[5]+k[6]+k[7]);CHECK(!k[3]);CHECK(k[2]>0&&k[7]>0);}
'''
said = {}


def run(name, root, changes):
    t = base.replace('GPU_ON', '')
    for a, b in [("T, out = H + r'\\out\\tree', H + r'\\out'", 'T, out = %r, %r' % (root, out + '\\' + name))] + COMMON + TIMING + changes:
        assert t.count(a) == 1, (name, t.count(a), a)
        t = t.replace(a, b)
    if name.startswith('after'):
        t = t.replace('GPU_ON', 'ios6leo_gpu_turns|=1U').replace('GPU_OFF', 'ios6leo_gpu_turns++')
    t = t.replace('GPU_ON', '(void)0').replace('GPU_OFF', '(void)0')
    os.makedirs(out + '\\' + name, exist_ok=True)
    f = out + '\\' + name + r'\test.py'
    with open(f, 'w', encoding='utf-8', newline='\n') as o:
        o.write(t)
    print('---- test:', name, flush=True)
    r = subprocess.run([sys.executable, '-B', f] + sys.argv[2:3], creationflags=0x40 | 0x08000000, capture_output=True, text=True)
    print(r.stdout + r.stderr[-3000:], flush=True)
    said[name] = r.stdout
    return r.returncode


FIRST = "for(double draw:{5.0,14.0,26.0})for(int mode=0;mode<3;mode++)run(mode,draw,0,s,true);"
fail = 0
# today's code: everything whole and in order, also when held up; the model's shared memory starves the panel in mode 2
fail |= run('before', before, [(GO, ' stalls=1;run(2,5.0,0,s*2,true);run(2,14.0,3000000ULL,s*2,true);stalls=0;\n' + GO)])
# the wanted property on today's code: must FAIL (the model's rule)
r = run('before_wanted', before, [(FIRST, FIRST + 'run(2,5.0,0,s,true);CHECK(!starved);')])
r = bool(r) and ': !starved' in said['before_wanted']                    # this reason and no other
print('today\'s code against "the panel never starves" (model):', 'fails, as expected' if r else 'NOT the expected failure')
fail |= not r
fail |= run('after', after, NEW_CODE + [(GO, SMI_TEST + GO)])
fail |= run('after_bad_memory', after, NEW_CODE + [(FIRST, 'smiBad=true;run(2,14.0,0,s,true);\n' + SMI_TEST)])
print('FAILED' if fail else 'CHECK DONE, ALL OK')
sys.exit(1 if fail else 0)
