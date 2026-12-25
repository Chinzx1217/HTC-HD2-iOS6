"""check.py SCRATCH-FOLDER   undo round trip, phone compile of kern_exec.c, PC test of the real handler with an invented display.
Writes only into SCRATCH-FOLDER."""
import ctypes
import importlib.util
import os
import subprocess
import sys

ctypes.windll.kernel32.SetPriorityClass(ctypes.c_void_p(-1), 0x40)
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
out = os.path.abspath(sys.argv[1])
spec = importlib.util.spec_from_file_location('mine', H + r'\apply.py')
mine = importlib.util.module_from_spec(spec)
spec.loader.exec_module(mine)
assert not out.lower().startswith(mine.W.lower())
X, KERN = mine.show3.X, mine.KERN
os.makedirs(out, exist_ok=True)
new = mine.build()
back = mine.build(True, new)
assert len(back) == 2 and all(open(f, 'rb').read() == t for f, t in back.items())
print('undo round trip: OK')
with open(out + r'\kern_exec.c', 'wb') as o:
    o.write(new[KERN])

BIN = r'E:\Tools\ndk-r23c\android-ndk-r23c\toolchains\llvm\prebuilt\windows-x86_64\bin' + '\\'
E, O = X + r'\BUILD\obj\EXPORT_HDRS', X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO\bsd\RELEASE'
defs = ('KERNEL KERNEL_PRIVATE XNU_KERNEL_PRIVATE PRIVATE BSD_KERNEL_PRIVATE BSD_BUILD __MACHO__=1 APPLE NeXT __APPLE_API_PRIVATE '
        '__APPLE_API_UNSTABLE ARM __arm__ ARCH_PRIVATE BOARD_CONFIG_QSD8250_LEO ARM_BOARD_CONFIG_QSD8250_LEO CONFIG_MAX_CLUSTERS=8')
cmd = [BIN + 'clang.exe', '-target', 'armv7-apple-ios6.0', '-c', '-o', out + r'\kern_exec.o', '-x', 'c', '-std=gnu99', '-fno-builtin', '-nostdinc',
       '-O2', '-mfpu=none', '-w', '-Werror=implicit-function-declaration'] + ['-D' + d for d in defs.split()]
cmd += ['-I' + O, '-include', O + r'\meta_features.h', '-iquote', H, '-iquote', X + r'\bsd\kern', '-I' + X + r'\bsd']
cmd += ['-I' + E + s for s in (r'\bsd', r'\osfmk', r'\libkern', r'\iokit', r'\pexpert', r'\security', r'\libsa', '')]
cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-idirafter', X + r'\osfmk\libsa', '-idirafter', X + r'\osfmk']
r = subprocess.run(cmd + [out + r'\kern_exec.c'], capture_output=True, text=True, creationflags=0x08000040)
if r.returncode:
    sys.exit('kern_exec.c phone compile FAILED\n' + r.stderr[:4000])
names = subprocess.run([BIN + 'llvm-nm.exe', out + r'\kern_exec.o'], capture_output=True, text=True).stdout
assert 'sysctl__kern_leosmi' in names and 'U _ios6leo_out_smi' in names
print('kern_exec.c phone compile: OK')
LOCAL = r'iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
SHOW, O = mine.show3.SHOW, X + r'\BUILD\obj\RELEASE_ARM_QSD8250_LEO\iokit\RELEASE'
for f, t in ((SHOW, open(SHOW, 'rb').read()), (mine.flicker2.THREE, new[mine.flicker2.THREE])):
    with open(out + '\\' + os.path.basename(f), 'wb') as o:
        o.write(t)
cmd = [BIN + 'clang++.exe', '-target', 'armv7-apple-ios6.0', '-c', '-o', out + r'\show.o', '-x', 'c++', '-std=gnu++98', '-fno-rtti', '-fno-exceptions',
       '-fno-builtin', '-nostdinc', '-O2', '-mfpu=none', '-w'] + ['-D' + d for d in defs.replace('BSD_KERNEL_PRIVATE BSD_BUILD', 'DRIVER_PRIVATE IOASSERT=0').split()]
cmd += ['-I' + O, '-include', O + r'\meta_features.h', '-iquote', out, '-iquote', X + '\\' + LOCAL]
cmd += ['-I' + E + s for s in (r'\iokit', r'\libkern', r'\osfmk', r'\bsd', r'\pexpert', r'\security', r'\libsa', '')]
cmd += ['-I' + X + r'\EXTERNAL_HEADERS', '-I' + X + r'\iokit', '-idirafter', X + r'\osfmk\libsa', '-idirafter', X + r'\osfmk']
r = subprocess.run(cmd + [out + '\\' + os.path.basename(SHOW)], capture_output=True, text=True, creationflags=0x08000040)
if r.returncode:
    sys.exit('display phone compile FAILED\n' + r.stderr[:4000])
print('IOS7LeoDisplay.cpp + IOS6LeoShow3.h phone compile: OK')

code = mine.EDITS[0][2][len(mine.LAST):].replace('#include "leo_smi.h"', open(H + r'\leo_smi.h', encoding='utf-8').read())
TEST = r'''
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <stdint.h>
#define CHECK(x) do{if(!(x)){printf("FAILED line %d: %s\n",__LINE__,#x);exit(1);}}while(0)
#define __unused
#define USER_ADDR_NULL 0
#define NULLVP 0
#define MAXPATHLEN 1024
#define EPERM 1
#define EINVAL 22
#define bzero(p,n) memset(p,0,n)
#define MALLOC_ZONE(p,t,n,a,b) p=(t)malloc(n)
#define FREE_ZONE(p,n,a) free(p)
#define SYSCTL_PROC(...)
typedef const char *vnode_t;
struct proc{vnode_t p_textvp;};static struct proc me;static struct proc *current_proc(void){return &me;}
static int held,root;static int vnode_getwithref(vnode_t v){(void)v;held++;return 0;}static void vnode_put(vnode_t v){(void)v;held--;}
static int vn_getpath(vnode_t v,char *p,int *n){(void)n;strcpy(p,v);return 0;}
static int kauth_cred_get(void){return 0;}static int uid=501;static int kauth_cred_getuid(int c){(void)c;return uid;}static int kauth_cred_issuser(int c){(void)c;return root;}
struct sysctl_req{const void *newptr;size_t newlen;void *oldptr;};
static int SYSCTL_IN(struct sysctl_req *r,void *p,size_t n){memcpy(p,r->newptr,n);return 0;}
static int SYSCTL_OUT(struct sysctl_req *r,const void *p,size_t n){memcpy(r->oldptr,p,n);return 0;}
static int show3=1,mode,wanted,in_use,fails,calls;
int ios6leo_show3_stats(uint32_t o[18]){if(!show3)return 0;memset(o,0xff,72);o[14]=(uint32_t)mode;return 1;}
int ios6leo_out_smi(int on){if(on<0)return wanted|in_use<<1;calls++;wanted=on;if(on&&fails)return fails;in_use=on&&mode==2;return 0;}
CODE
static struct leo_smi_state s;
static int ask(void){struct sysctl_req r={0,0,&s};return sysctl_leosmi(0,0,0,&r);}
static int put(unsigned v,unsigned on,size_t n){struct leo_smi_set i={v,on};struct sysctl_req r={&i,n,&s};return sysctl_leosmi(0,0,0,&r);}
int main(void){
 CHECK(sizeof s==24&&sizeof(struct leo_smi_set)==8);
 me.p_textvp="/Applications/Weather.app/Weather";
 CHECK(!ask()&&s.version==1&&s.have&&!s.wanted&&!s.in_use&&!s.last_result&&s.mode==0);
 CHECK(put(1,1,8)==EPERM);me.p_textvp="/var/mobile/Applications/X/Preferences.app/Preferences";CHECK(put(1,0,8)==EPERM);me.p_textvp=0;CHECK(put(1,0,8)==EPERM);
 {static const char *no[]={"/Preferences.app/Preferences","/x","/private/var/mobile/Preferences.app/Preferences","/ApplicationsXX/Preferences.app/Preferences","/private/var/stash/Applications.a1/Weather.app/Weather","/private/var/stash/Applications.a1/Preferences.app/PreferencesX"};
 for(unsigned i=0;i<6;i++){me.p_textvp=no[i];CHECK(put(1,0,8)==EPERM);}}
 me.p_textvp="/private/var/stash/Applications.a1b2c3/Preferences.app/Preferences";CHECK(!put(1,0,8)&&calls==1);calls=0;uid=502;CHECK(put(1,0,8)==EPERM);uid=501;
 me.p_textvp="/Applications/Preferences.app/Preferences";
 CHECK(put(2,1,8)==EINVAL&&put(1,2,8)==EINVAL&&put(1,0xffffffffu,8)==EINVAL&&put(1,1,4)==EINVAL&&!calls);
 CHECK(!put(1,1,8)&&s.last_result==-3&&!s.wanted&&!calls);
 mode=2;CHECK(!put(1,1,8)&&!s.last_result&&s.wanted&&s.in_use&&s.mode==2);
 mode=0;in_use=0;CHECK(!ask()&&s.wanted&&!s.in_use);CHECK(!put(1,0,8)&&!s.wanted&&!s.last_result);
 mode=2;for(fails=-4;fails<-2;fails++){CHECK(!put(1,1,8)&&s.last_result==fails&&!s.wanted&&!s.in_use);}fails=0;
 me.p_textvp="/usr/sbin/x";root=1;CHECK(!put(1,1,8)&&s.in_use);
 show3=0;CHECK(!ask()&&!s.have&&!s.wanted&&!s.mode);CHECK(put(1,0,8)==EINVAL);CHECK(!held);
 printf("handler: OK\n");return 0;}
'''
with open(out + r'\t.c', 'w', encoding='utf-8', newline='\n') as o:
    o.write(TEST.replace('CODE', code))
MSYS = r'E:\Tools\msys64\ucrt64\bin'
os.environ['PATH'] = MSYS + ';' + os.environ['PATH']
r = subprocess.run([MSYS + r'\gcc.exe', '-x', 'c', '-std=gnu99', '-w', '-o', out + r'\t.exe', out + r'\t.c'], capture_output=True, text=True, creationflags=0x08000040)
if r.returncode:
    sys.exit('PC compile FAILED\n' + r.stderr[:3000])
r = subprocess.run([out + r'\t.exe'], capture_output=True, text=True, timeout=60, creationflags=0x08000000)
print(r.stdout, 'FAILED' if r.returncode else 'CHECK DONE, ALL OK')
sys.exit(r.returncode)
