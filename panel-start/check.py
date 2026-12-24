"""check.py [seconds]   undo round trip, phone compile, and show3's test with and without the start command. Writes only into out."""
import ctypes
import importlib.util
import os
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
W, out = os.path.dirname(H), H + r'\out'
spec = importlib.util.spec_from_file_location('mine', H + r'\apply.py')
mine = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mine)
show3 = mine.show3
X, A = show3.X, show3.A
new = mine.build()
back = mine.build(True, new)
assert all(open(f, 'rb').read() == t for f, t in back.items())
print('undo round trip: OK')
place = {}
for f, t in new.items():
    place[f] = out + '\\' + os.path.basename(f)
    with open(place[f], 'wb') as o:
        o.write(t)
E, R = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO'
CLANG = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
defs = ('KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE '
        'ARM __arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO')
for f in (show3.PE, show3.SER):
    c = f.endswith('.c')
    O, here = R + (r'\pexpert\RELEASE' if c else r'\iokit\RELEASE'), X + r'\pexpert\arm' if c else A
    lang = ['-x', 'c', '-std=gnu99', '-DPEXPERT_KERNEL_PRIVATE'] if c else ['-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions']
    cmd = [CLANG, '-target', 'armv7-apple-ios6.0', '-c', '-o', place[f] + '.o'] + lang
    cmd += ['-fno-builtin', '-nostdinc', '-O2', '-mfpu=none', '-w', '-Werror=implicit-function-declaration'] + ['-D' + d for d in defs.split()]
    cmd += ['-I' + O, '-include', O + r'\meta_features.h', '-iquote', out, '-iquote', here]
    cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
    cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + (r'\pexpert' if c else r'\iokit'), '-idirafter', X + r'\osfmk\libsa', '-idirafter', X + r'\osfmk']
    r = subprocess.run(cmd + [place[f]], capture_output=True, text=True, creationflags=0x40 | 0x08000000)
    print(os.path.basename(f), 'phone compile:', 'FAILED\n' + r.stderr[:3000] if r.returncode else 'OK')
    if r.returncode:
        sys.exit('FAILED')

base = open(W + r'\show3\test.py', encoding='utf-8').read()
write = " if(o==0x28)status&=~v;\n"
end = r'printf("\nALL OK\n");'
count = [(write, write + " if(o==0x44)++starts;\n"), ("static uint32_t status;\n", "static uint32_t status,starts;\n")]


def variant(name, on, changes):
    t = base
    for a, b in [("T, out = H + r'\\out\\tree', H + r'\\out'", 'T, out = %r, %r' % (X, out)),
                 ("H = os.path.dirname(os.path.abspath(__file__))", 'H = %r' % (W + r'\show3')),
                 ("pe = read(T + r'\\pexpert\\arm\\pe_qsd8250_leo.c')", 'pe = read(%r)' % place[show3.PE]),
                 ("'#include \"%s\"' % (H + r'\\leo_show3_panel.h')", "'#include \"%%s\"' %% (%r)" % place[mine.PANEL]),
                 (" CHECK(ios6leo_ppp_prepare());\n", " CHECK(ios6leo_ppp_prepare());(void)ios6leo_panel_start(%d);\n" % on)] + count + changes:
        assert t.count(a) == 1, a
        t = t.replace(a, b)
    f = out + '\\test_' + name + '.py'
    with open(f, 'w', encoding='utf-8', newline='\n') as o:
        o.write(t)
    print('---- test:', name, flush=True)
    r = subprocess.run([sys.executable, f] + sys.argv[1:], creationflags=0x40)
    if r.returncode:
        sys.exit('FAILED ' + name)


variant('as_before', 1, [(end, 'CHECK(starts>100);CHECK(ios6leo_panel_start(-1)==1);' + end)])
# the panel gives done by itself: never a start command, except where the test stops the panel on purpose
variant('left_out', 0, [(' for(int what=0;what<4;what++){\n', ' CHECK(!starts&&ios6leo_panel_start(-1)==0);printf("no start command given\\n");\n for(int what=0;what<4;what++){\n'),
                        (end, 'printf("\\ncame back by itself: %u",ios6leo_panel_start(-1)>>1);' + end)])
# a panel that gives done only once a start command was seen: it must come back by itself, no picture lost
variant('needs_it', 0, [("else{if(!panelStops)status|=1U<<14;", "else{if(!panelStops&&starts)status|=1U<<14;"),
                        (end, 'CHECK(starts>0&&ios6leo_panel_start(-1)>=3);printf("\\ncame back by itself: %u",ios6leo_panel_start(-1)>>1);' + end)])
print('CHECK DONE')
