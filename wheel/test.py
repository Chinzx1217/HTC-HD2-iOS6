"""test.py   PC test of the wheel's drawing: exact places, brightness, turning, and a picture as the 480x800 panel shows it (out/wheel.png)."""
import os
import struct
import subprocess
import zlib
H = os.path.dirname(os.path.abspath(__file__))
O = H + '\\out'
os.makedirs(O, exist_ok=True)
G = r'E:\Tools\msys64\ucrt64\bin'
C = '''#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "../leo_wheel_draw.h"
int main(void){unsigned char *p=malloc(614400+64);FILE *f=fopen("frames.bin","wb");memset(p+614400,0x5a,64);
for(unsigned s=0;s<12;s++){memset(p,0,614400);for(unsigned i=3;i<614400;i+=4)p[i]=255;leo_wheel_draw(p,s);fwrite(p,1,614400,f);}
for(int i=0;i<64;i++)if(p[614400+i]!=0x5a)return 2;
fclose(f);return 0;}'''
with open(O + '\\t.c', 'w') as f:
    f.write(C)
env = dict(os.environ, PATH=G + ';' + os.environ['PATH'])
subprocess.run([G + r'\gcc.exe', '-O1', '-Wall', '-Wextra', '-Werror', '-o', O + '\\t.exe', O + '\\t.c'], check=True, env=env)
subprocess.run([O + '\\t.exe'], check=True, cwd=O, env=env)
with open(O + '\\frames.bin', 'rb') as f:
    raw = f.read()
fr = [raw[i * 614400:(i + 1) * 614400] for i in range(12)]


def px(f, x, y):
    return f[(y * 320 + x) * 4]


lit = [(x, y) for y in range(480) for x in range(320) if px(fr[0], x, y)]
x0, x1, y0, y1 = min(x for x, _ in lit), max(x for x, _ in lit), min(y for _, y in lit), max(y for _, y in lit)
wide, tall = (x1 - x0 + 1) * 1.5, (y1 - y0 + 1) * 800 / 480
print('on the glass %.1f x %.1f pixels, middle %.1f, %.1f' % (wide, tall, (x0 + x1 + 1) / 2 * 1.5, (y0 + y1 + 1) / 2 * 800 / 480))
assert abs(wide - tall) <= 3.4 and (x0 + x1 + 1, y0 + y1 + 1) == (320, 480)          # one pixel of the small picture either way
for f in fr:
    assert f[3::4] == b'\xff' * 153600 and f[0::4] == f[1::4] == f[2::4]
top = [max(px(f, x, y) for x in range(158, 162) for y in range(y0, y0 + 6)) for f in fr]
print('the spoke at the top, step 0 to 11:', top)
assert all(top[k] > top[k + 1] for k in range(11)) and 55 <= top[11] <= 75
right = [max(px(f, x, y) for x in range(x1 - 5, x1 + 1) for y in range(238, 242)) for f in fr]
assert right.index(max(right)) == 3, 'does not turn clockwise'
rows = b''                                          # steps 0..3 side by side, as on the glass
for y in range(360, 440):
    rows += b'\0' + b''.join(bytes(px(f, int(x / 1.5), int(y * 480 / 800)) for x in range(200, 280)) for f in fr[:4])


def z(k, b):
    return struct.pack('>I', len(b)) + k + b + struct.pack('>I', zlib.crc32(k + b))


with open(O + '\\wheel.png', 'wb') as f:
    f.write(b'\x89PNG\r\n\x1a\n' + z(b'IHDR', struct.pack('>IIBBBBB', 320, 80, 8, 0, 0, 0, 0)) + z(b'IDAT', zlib.compress(rows)) + z(b'IEND', b''))
for n in ('t.c', 't.exe', 'frames.bin'):
    os.remove(O + '\\' + n)
print('ALL OK')
