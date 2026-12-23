"""Exercise the actual kernel ASL probe against malformed 32-bit messages.

The regression is reading unchecked descriptors/user lengths or flooding the
boot logger. Only unavailable kernel copyin/CAS/process services are doubled.
"""
from pathlib import Path
import subprocess
import tempfile
import unittest

SOURCE = Path(__file__).resolve().parents[3] / 'xnu/osfmk/ipc/mach_msg.c'

class ProbeTest(unittest.TestCase):
    def test_bounded_payload_and_malformed_messages(self):
        source = SOURCE.read_text()
        start = source.find('/* run16 ASL diagnostic begin */')
        self.assertGreaterEqual(start, 0, 'missing bounded ASL payload diagnostic')
        probe = source[start:source.index('/* run16 ASL diagnostic end */', start)]
        prefix = r'''
#include <stdint.h>
#include <stdio.h>
#include <stdarg.h>
#include <string.h>
#include <assert.h>
typedef uint32_t UInt32;
#ifndef __APPLE__
typedef uintptr_t user_addr_t;
#endif
typedef uint32_t mach_msg_size_t;
typedef struct { uint32_t msgh_bits,msgh_size,remote,local,reserved; int32_t msgh_id; } mach_msg_header_t;
typedef struct { uint32_t msgh_descriptor_count; } mach_msg_body_t;
typedef struct { uint32_t address,size; uint8_t deallocate,copy,pad1,type; } mach_msg_ool_descriptor32_t;
#define MACH_MSGH_BITS_COMPLEX 0x80000000U
#define MACH_MSG_OOL_DESCRIPTOR 1
static int wide, fault, copies;
static unsigned int requested;
static char name[32]="SpringBoard", payload[2000], output[40000];
static int current_task(void) { return 1; }
static int task_has_64BitAddr(int task) { (void)task; return wide; }
static int proc_selfpid(void) { return 22; }
static void proc_name(int pid,char *out,int n) { (void)pid; snprintf(out,n,"%s",name); }
static int OSCompareAndSwap(UInt32 a,UInt32 b,volatile UInt32 *p) { if(*p!=a)return 0; *p=b;return 1; }
static int copyin(user_addr_t addr,void *out,unsigned int n) {
 copies++;requested=n;if(fault || addr!=0x1000 || n>sizeof(payload))return 14;
 memcpy(out,payload,n);return 0;
}
static int capture(const char *fmt,...) {
 va_list ap;va_start(ap,fmt);int n=vsnprintf(output+strlen(output),sizeof(output)-strlen(output),fmt,ap);va_end(ap);return n;
}
#define printf capture
'''
        harness = r'''
int main(void) {
 struct { mach_msg_header_t h;mach_msg_body_t b;mach_msg_ool_descriptor32_t d;uint32_t tail[4]; } m;
 memset(&m,0,sizeof(m));m.h.msgh_id=118;m.h.msgh_size=sizeof(m);m.h.msgh_bits=MACH_MSGH_BITS_COMPLEX;
 m.b.msgh_descriptor_count=1;m.d.address=0x1000;m.d.type=MACH_MSG_OOL_DESCRIPTOR;m.d.size=9;
 memcpy(payload,"why\n\0bad!",9);
 ios6leo_asl_send_probe(&m.h);assert(copies==1 && requested==9);assert(strstr(output,"why..bad!"));
 m.h.msgh_size=28;ios6leo_asl_send_probe(&m.h);assert(copies==1);m.h.msgh_size=sizeof(m);
 m.b.msgh_descriptor_count=2;ios6leo_asl_send_probe(&m.h);assert(copies==1);m.b.msgh_descriptor_count=1;
 m.d.type=2;ios6leo_asl_send_probe(&m.h);assert(copies==1);m.d.type=1;
 wide=1;ios6leo_asl_send_probe(&m.h);assert(copies==1);wide=0;
 strcpy(name,"other");ios6leo_asl_send_probe(&m.h);assert(copies==1);strcpy(name,"SpringBoard");
 m.d.address=0xfffffff0U;m.d.size=32;ios6leo_asl_send_probe(&m.h);assert(copies==1);m.d.address=0x1000;
 m.d.size=2000;memset(payload,'A',sizeof(payload));ios6leo_asl_send_probe(&m.h);assert(copies==2 && requested==1536);
 fault=1;ios6leo_asl_send_probe(&m.h);assert(copies==3);assert(strstr(output,"copy-error=14"));fault=0;
 for(int i=0;i<80;i++)ios6leo_asl_send_probe(&m.h);assert(copies==32);
 return 0;
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            c=Path(tmp)/'probe.c'; exe=Path(tmp)/'probe'
            c.write_text(prefix+probe+harness)
            subprocess.run(['cc','-std=c99','-Wall','-Wextra','-Werror',str(c),'-o',str(exe)],check=True)
            subprocess.run([str(exe)],check=True)

if __name__ == '__main__': unittest.main()
