"""make_glass.py   leo_wheel_glass.h: the wheel for the 480x800 glass, square pixels, 37 points = 55.5 pixels; and a PC test of it"""
import math
import os
import subprocess
H = os.path.dirname(os.path.abspath(__file__))
W, N, S = 56, 12, 8
IN, OUT, HALF = 13.5, 25.5, 2.25


def spoke(x, y):
    for k in range(N):
        dx, dy = math.sin(2 * math.pi * k / N), -math.cos(2 * math.pi * k / N)
        t = max(IN, min(OUT, x * dx + y * dy))
        if math.hypot(x - t * dx, y - t * dy) <= HALF:
            return k
    return -1


rows = []
for j in range(W):
    row = []
    for i in range(W):
        hit = [0] * N
        for b in range(S):
            for c in range(S):
                k = spoke(i + (c + .5) / S - W / 2, j + (b + .5) / S - W / 2)
                if k >= 0:
                    hit[k] += 1
        best = max(range(N), key=lambda k: hit[k])
        row.append(best << 8 | round(hit[best] * 255 / 64) if hit[best] else 0)
    rows.append('{' + ','.join(map(str, row)) + '}')
with open(H + r'\leo_wheel_glass.h', 'w', newline='\n') as f:
    f.write('''/* made by work/shutdown/b27b/make_glass.py: spoke number << 8 | how much of the pixel it covers. Own drawing. */
#ifndef LEO_WHEEL_GLASS_H
#define LEO_WHEEL_GLASS_H
#include <stdint.h>
#define LEO_GLASS_W %dU
static const unsigned short leo_wheel_glass[LEO_GLASS_W][LEO_GLASS_W]={
%s
};
/* 480 pixels a row, 0xAARRGGBB. Only the square in the middle is written */
static void leo_wheel_glass_draw(volatile uint32_t *to,unsigned step)
{
 for(unsigned y=0;y<LEO_GLASS_W;y++){
  volatile uint32_t *p=to+((800U-LEO_GLASS_W)/2U+y)*480U+(480U-LEO_GLASS_W)/2U;
  for(unsigned x=0;x<LEO_GLASS_W;x++){
   const unsigned v=leo_wheel_glass[y][x],behind=(step%%12U+12U-(v>>8))%%12U,light=(v&255U)*(255U-behind*191U/11U)/255U;
   p[x]=0xff000000U|light*0x10101U;
  }
 }
}
#endif
''' % (W, ',\n'.join(rows)))
G = r'E:\Tools\msys64\ucrt64\bin'
C = r'''#include <stdio.h>
#include <string.h>
#include "leo_wheel_glass.h"
static uint32_t p[480*800+32];
int main(void){int top[12];for(unsigned s=0;s<12;s++){for(int i=0;i<480*800+32;i++)p[i]=0x12345678;leo_wheel_glass_draw(p,s);int n=0;
for(int i=0;i<480*800+32;i++)if(p[i]!=0x12345678){int x=i%480,y=i/480;if(x<212||x>=268||y<372||y>=428)return 1;n++;}if(n!=56*56)return 2;
for(int y=0;y<800;y++)for(int x=0;x<480;x++)if(x>=212&&x<268&&y>=372&&y<428){uint32_t v=p[y*480+x]&255;if(p[y*480+x]!=(0xff000000u|v*0x10101u))return 3;}
top[s]=p[378*480+240]&255;}
for(int s=0;s<12;s++)printf("%d ",top[s]);for(int s=0;s<11;s++)if(top[s]<=top[s+1])return 4;
leo_wheel_glass_draw(p,3);if((p[400*480+261]&255)!=255)return 5;puts("ALL OK");return 0;}'''
with open(H + r'\t.c', 'w') as f:
    f.write(C)
env = dict(os.environ, PATH=G + ';' + os.environ['PATH'])
subprocess.run([G + r'\gcc.exe', '-O1', '-Wall', '-Wextra', '-Werror', '-Wno-misleading-indentation', '-o', H + r'\t.exe', H + r'\t.c'], check=True, env=env)
r = subprocess.run([H + r'\t.exe'], env=env)
os.remove(H + r'\t.c')
os.remove(H + r'\t.exe')
print('exit', r.returncode)