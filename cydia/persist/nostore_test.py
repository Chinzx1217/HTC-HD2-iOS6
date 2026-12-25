"""nostore_test.py SCRATCH-DIR   PC test of the NOSTORE marker: the text of persistForbidden() from step2.py, compiled with the kernel's own fat_locator.c,
against the emulator's card (only read); the directory entry is laid over it in memory."""
import os
import re
import struct
import subprocess
import sys

W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
RAW, OUT = W + r'\qemu\sd\virtual-sd.img', os.path.abspath(sys.argv[1])
GCC = r'E:\Tools\msys64\ucrt64\bin\g++.exe'
sys.path.insert(0, W + r'\wifi-panel\tools')
import fatfile  # noqa: E402

f = fatfile.FatFile(RAW, 'ios6/ROOTFS.HFS')                 # find the free entry in ios6
with open(RAW, 'rb') as g:
    g.seek(f.base + 44)
    root = struct.unpack('<I', g.read(4))[0]
    folder, _s, is_dir = f._find(root, 'ios6')
    assert is_dir
    entry = None
    for c in f._chain(folder):
        g.seek(f.data_off + (c - 2) * f.csize)
        d = g.read(f.csize)
        entry = next((f.data_off + (c - 2) * f.csize + i for i in range(0, len(d), 32) if d[i] in (0, 0xE5)), None)
        if entry:
            free = c
            break
text = open(W + r'\cydia\step2.py', encoding='utf-8').read()
fn = re.search(r'static bool persistForbidden.*?\n}\n', text, re.S).group()
src = '''#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "fat_locator.h"
#define IOS6_LEO_PERSIST_AREAS 64U
struct LeoPersistState{fl32_extent area[64];};
%s
static FILE *f;static uint8_t put[32];static uint64_t at;static bool bad;
static int rd(void *,uint64_t lba,uint8_t *o){if(_fseeki64(f,(long long)lba*512,0)||fread(o,1,512,f)!=512)return 1;
 if(put[0]&&at/512==lba)memcpy(o+at%%512,put,32);return bad;}
int main(int,char **v){
 static fl32_work w;static LeoPersistState s;fl32_limits limits={32768U,128U,0ULL};const uint8_t dir[]="IOS6       ";
 f=fopen(v[1],"rb");_fseeki64(f,0,2);fl32_io io={0,rd,(uint64_t)_ftelli64(f)/512};at=%dULL;uint32_t c=%uU;int wrong=0;
 struct{const char *n;uint8_t attr;uint32_t cluster,size;bool want;const char *say;}t[]={
  {0,0,0,0,false,"nothing there"},{"NOSTORE    ",0x10,c,0,true,"folder NOSTORE"},{"NOSTORE    ",0x20,0,0,true,"empty file NOSTORE"},
  {"NOSTORE TXT",0x20,0,0,true,"empty NOSTORE.TXT"},{"NOSTORE TXT",0x20,c,5,true,"NOSTORE.TXT with text"},{"NOSTORE1TXT",0x20,0,0,false,"another name"},{0,0,0,0,true,"card cannot be read"}};
 for(unsigned i=0;i<7;++i){memset(put,0,32);bad=i==6;if(t[i].n){memcpy(put,t[i].n,11);put[11]=t[i].attr;put[26]=t[i].cluster;put[27]=t[i].cluster>>8;put[20]=t[i].cluster>>16;put[28]=t[i].size;}
  bool r=persistForbidden(&io,&limits,&w,dir,&s);printf("%%-5s %%s: %%s\\n",r==t[i].want?"OK":"WRONG",t[i].say,r?"start without storage":"storage allowed");wrong|=r!=t[i].want;}
 return wrong;}
''' % (fn, entry, folder)
os.makedirs(OUT, exist_ok=True)
cpp, exe = OUT + r'\nostore.cpp', OUT + r'\nostore.exe'
with open(cpp, 'w') as g:
    g.write(src)
env = dict(os.environ, PATH=os.path.dirname(GCC) + ';' + os.environ['PATH'])
obj = OUT + r'\fat.o'
subprocess.run([GCC.replace('g++', 'gcc'), '-O1', '-c', A + r'\fat_locator.c', '-o', obj], check=True, env=env)
subprocess.run([GCC, '-O1', '-Wall', '-static', '-I' + A, cpp, obj, '-o', exe], check=True, env=env)
sys.exit(subprocess.run([exe, RAW], env=env).returncode)
