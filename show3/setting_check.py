"""setting_check.py [seconds]   phone compile of the two files of setting.py, undo round trip, and test.py with the setting added.
Reads the tree, writes only into show3\\out."""
import ctypes
import os
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, H)
import apply  # noqa: E402
import setting  # noqa: E402

out, X = H + r'\out', apply.X
new = setting.build()
E, start = setting.EDITS, {f: open(f, 'rb').read() for f in new}
apply.EDITS = E
back = apply.build(True, new)
assert back == start and new != start
print('undo round trip: OK')
os.makedirs(out + r'\setting', exist_ok=True)
place = {f: out + '\\setting\\' + os.path.basename(f) for f in new}
for f, t in new.items():
    with open(place[f], 'wb') as o:
        o.write(t)
S, R = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO\iokit\RELEASE'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
defs = ('KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE '
        'ARM __arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO')
for f in new:
    cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-c', '-o', place[f] + '.o', '-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions',
           '-Wno-overloaded-virtual', '-Wno-inconsistent-missing-override', '-Wno-deprecated-register', '-fno-builtin', '-nostdinc', '-O2', '-mfpu=none', '-Wall',
           '-Wno-unknown-warning-option', '-Wno-nullability-completeness', '-Wno-parentheses', '-Wno-incompatible-library-redeclaration', '-Wno-undef-prefix']
    cmd += ['-D' + d for d in defs.split()] + ['-I' + R, '-include', R + r'\meta_features.h', '-iquote', apply.A]
    cmd += ['-I' + S + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
    cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit', '-idirafter', X + r'\osfmk\libsa', '-idirafter', X + r'\osfmk']
    r = subprocess.run(cmd + [place[f]], capture_output=True, text=True, creationflags=0x40 | 0x08000000)
    print(os.path.basename(f), 'phone compile:', 'FAILED' if r.returncode else 'OK', '\n'.join(x for x in r.stderr.splitlines() if ' error' in x or 'warning' in x)[:2000])
    if r.returncode:
        sys.exit('FAILED')

# test.py on the sources of the tree as they are now, with the setting
t = open(H + r'\test.py', encoding='utf-8').read()


def put(a, b):
    global t
    assert t.count(a) == 1, a
    t = t.replace(a, b)


put("T, out = H + r'\\out\\tree', H + r'\\out'", 'T, out = %r, %r' % (X, out))
put("ppp = read(", "TREE_SHOW = %r\nppp = read(" % place[apply.SHOW])
put("show = read(A + r'\\IOS7LeoDisplay.cpp')", 'show = read(TREE_SHOW)')
put('CHECK(ios6leo_async_present(2)==-3&&asyncMode==1);picture();calm();', '''CHECK(ios6leo_async_present(2)==-3&&asyncMode==1);picture();calm();
  CHECK(!ios6leo_async_setting(0)&&asyncMode==0&&!(ios6leo_async_state()&2));picture();
  for(int i=0;i<3;i++){CHECK(!ios6leo_async_setting(1)&&asyncMode==1&&asyncEnabled&&(ios6leo_async_state()&2));picture();}calm();''')
put(' ios7lab_show3_init();ios7lab_async_present_init();CHECK(show3Reserved&&!asyncEnabled);\n', ''' ios7lab_show3_init();ios7lab_async_present_init();CHECK(show3Reserved&&!asyncEnabled);
 for(int i=0;i<40;i++){int on=i%3!=1;CHECK(!ios6leo_async_setting(on));CHECK(asyncMode==(on?2:0)&&asyncEnabled==(on!=0)&&(ios6leo_async_state()&2)==(on?2u:0u));picture();picture();if(i%7==0)calm();}
 CHECK(!ios6leo_async_setting(1));CHECK(!ios6leo_async_present(1)&&asyncMode==1);picture();CHECK(!ios6leo_async_setting(1)&&asyncMode==2);picture();CHECK(!ios6leo_async_present(0)&&asyncMode==0);picture();calm();
 CHECK(!ios6leo_async_setting(0));{std::lock_guard<std::recursive_mutex> g(hw);advance();CHECK(word_at(scanned)==number);}
 printf("setting on = mode 2, off = 0, again and again; serial 0 and 1 still work beside it: OK\\n");fflush(stdout);
''')
put("H = os.path.dirname(os.path.abspath(__file__))", "H = %r" % H)
with open(out + r'\setting_test.py', 'w', encoding='utf-8', newline='\n') as f:
    f.write(t)
sys.exit(subprocess.run([sys.executable, out + r'\setting_test.py'] + sys.argv[1:], creationflags=0x40).returncode)
