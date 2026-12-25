"""check_safe.py [compile] [chain FILM.mp4 ...]   Writes only into vdec-next\\out\\safe.
compile: places, undo round trip, phone compile of the serial driver with the changed headers.
chain:   tests\\chain_test.c against the changed headers and the YouTube agent's player sources of now (copies)."""
import ctypes
import os
import re
import shutil
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, H)
import apply_safe as mine  # noqa: E402

N, W, A, X = os.path.dirname(H), mine.W, mine.A, mine.show3.X
OUT = N + r'\out\safe'
QUIET = 0x40 | 0x08000000
for d in ('kernel', 'app', 'tests'):
    os.makedirs(OUT + '\\' + d, exist_ok=True)

if mine.MARK in mine.read(mine.CORE):
    new = {f: mine.read(f) for f in (mine.CORE, mine.FILM, mine.DRV)}
    print('it is in the tree')
else:
    new = mine.build()
    back = mine.build(True, new)
    assert all(mine.read(f) == t for f, t in back.items())
    print('undo round trip: OK')
for n in ('leo_sps.h', 'hd2vdec_abi.h', 'IOS6LeoVdecClip.inc'):
    shutil.copyfile(A + '\\' + n, OUT + '\\kernel\\' + n)
for f, t in new.items():
    with open(OUT + '\\kernel\\' + os.path.basename(f), 'wb') as o:
        o.write(t)


def compile_it():
    E, R = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO'
    clang = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin\clang++.exe'
    defs = ('KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE DRIVER_PRIVATE __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE __APPLE_API_UNSTABLE '
            'ARM __arm__ ARCH_PRIVATE IOASSERT=0 BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO')
    O = R + r'\iokit\RELEASE'
    names = []
    for kern in (A, OUT + r'\kernel'):                     # as it is now, then changed
        place = OUT + r'\IOS6LeoUSBSerial.cpp'             # not beside the headers: -iquote decides
        shutil.copyfile(mine.show3.SER, place)
        cmd = [clang, '-target', 'armv7-apple-ios6.0', '-c', '-o', place + '.o', '-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions']
        cmd += ['-fno-builtin', '-nostdinc', '-O2', '-mfpu=none', '-w', '-Werror=implicit-function-declaration'] + ['-D' + d for d in defs.split()]
        cmd += ['-I' + O, '-include', O + r'\meta_features.h', '-iquote', kern, '-iquote', A]
        cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
        cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit', '-idirafter', X + r'\osfmk\libsa', '-idirafter', X + r'\osfmk', place]
        r = subprocess.run(cmd, capture_output=True, text=True, creationflags=QUIET)
        if r.returncode:
            sys.exit('phone compile FAILED\n' + r.stderr[:5000])
        r = subprocess.run([os.path.dirname(clang) + r'\llvm-nm.exe', place + '.o'], capture_output=True, text=True, creationflags=QUIET)
        names.append(set(re.findall(r' U (\S+)', r.stdout)))
        print('phone compile OK,', os.path.getsize(place + '.o'), 'bytes; changed text in it:', b'MODEM CRASHED' in mine.read(place + '.o'))
    print('new outside names:', ' '.join(sorted(names[1] - names[0])) or 'none')


def chain(films):
    y = W + r'\youtube'
    for n in ('tube.c', 'tube.h', 'hd2vdec.c', 'hd2vdec.h', 'index.c', 'index.h'):
        if os.path.exists(y + '\\app\\' + n):
            shutil.copyfile(y + '\\app\\' + n, OUT + '\\app\\' + n)
    for n in ('leo_sps.h', 'hd2vdec_abi.h'):
        assert mine.read(y + '\\app\\' + n) == mine.read(A + '\\' + n), n
    text = mine.read(N + r'\tests\chain_test.c').decode()
    with open(OUT + r'\tests\chain_test.c', 'wb') as o:
        o.write(text.encode())
    u = lambda p: p.replace('\\', '/')
    sh = '''export PATH=/usr/bin:$PATH
cd "%s" || exit 1
Y="%s"
sed "s/WORTH = 200000/WORTH = 100/" app/index.c > app/index_small.c
gcc -DLEO_VDEC_H_RESET -std=gnu11 -O1 -g -Wall -Wno-unused-parameter -Wno-unused-function -I app -I kernel -I "$Y/app" -I "$Y/out/ffmpeg-host/include" -o chain_test.exe tests/chain_test.c app/hd2vdec.c app/index_small.c -L "$Y/out/ffmpeg-host/lib" -lavformat -lavcodec -lavutil -lm -lpthread -lbcrypt || exit 1
timeout 3000 ./chain_test.exe %s
echo "exit $?"
''' % (u(OUT), u(y), ' '.join('"$Y/samples/%s"' % f for f in films))
    with open(OUT + r'\chain.log', 'w') as o:
        subprocess.run([r'E:\Tools\msys64\usr\bin\bash.exe', '-c', sh], stdout=o, stderr=subprocess.STDOUT, creationflags=QUIET)
    with open(OUT + r'\chain.log', errors='replace') as i:
        print(i.read()[-5000:])


if 'chain' in sys.argv:
    chain(sys.argv[sys.argv.index('chain') + 1:])
else:
    compile_it()
