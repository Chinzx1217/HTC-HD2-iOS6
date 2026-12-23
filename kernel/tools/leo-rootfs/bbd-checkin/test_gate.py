#!/usr/bin/env python3
"""Run the actual gate's C control flow on the host; hardware ABI is separate."""
import pathlib
import subprocess
import tempfile
import unittest

HERE = pathlib.Path(__file__).resolve().parent

HARNESS = r'''
#include <stdint.h>
#include <stdarg.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
static int normal, hash_error, blob_error, mutate, calls, hash_calls, mutate_after;
static const unsigned char expected[20] = {
  0xa8,0xd1,0x16,0x73,0xe9,0x82,0x3b,0x38,0x18,0x11,
  0xfc,0xcb,0xc7,0x9e,0x0e,0x69,0x19,0xab,0xf2,0x32};
int original_helper(const uint32_t *token, const void *key) { return normal; }
int gate_syscall(int number, ...) {
  va_list a; va_start(a, number);
  int pid=va_arg(a,int), op=va_arg(a,int);
  unsigned char *out=va_arg(a,unsigned char*);
  unsigned size=va_arg(a,unsigned);
  const uint32_t *token=va_arg(a,const uint32_t*);
  va_end(a); calls++;
  if (number!=170 || pid!=20 || token[5]!=20 || token[7]!=12) return -1;
  if (op==5 && size==20) {
    ++hash_calls;
    if(hash_error) return -1;
    memcpy(out,expected,20); if(mutate || (mutate_after && hash_calls>1))out[19]^=1; return 0;
  }
  if(op==7 && size==8) {
    memset(out,0,8); out[6]=0x0f; out[7]=0x44;
    if(blob_error==2) out[7]=0x45;
    return -1;
  }
  return -1;
}
int gate_errno(void) { return blob_error==1 ? 22 : 34; }
#include "gate.c"
#define REQUIRE(x) do {if(!(x)){fprintf(stderr,"failed: %s\n",#x);return 1;}}while(0)
int main(void) {
 uint32_t t[8]={0xffffffff,501,501,501,501,20,0,12};
 normal=1; REQUIRE(checkin_gate(t,0)==1); REQUIRE(calls==0);
 normal=0; REQUIRE(checkin_gate(t,0)==1);
 mutate_after=1;hash_calls=0;REQUIRE(checkin_gate(t,0)==0);mutate_after=0;
 mutate=1; REQUIRE(checkin_gate(t,0)==0); mutate=0;
 hash_error=1; REQUIRE(checkin_gate(t,0)==0); hash_error=0;
 t[1]=0; REQUIRE(checkin_gate(t,0)==0);t[1]=501;
 t[3]=0; REQUIRE(checkin_gate(t,0)==0);t[3]=501;
 t[7]=13; REQUIRE(checkin_gate(t,0)==0);t[7]=12;
 t[5]=0; REQUIRE(checkin_gate(t,0)==0);t[5]=20;
 blob_error=1; REQUIRE(checkin_gate(t,0)==0);
 blob_error=2; REQUIRE(checkin_gate(t,0)==0);
 puts("gate: original path + 9 fail-closed cases passed"); return 0;
}
'''

class GateTests(unittest.TestCase):
    def test_original_springboard_only_fallback(self):
        self.assertTrue((HERE / 'gate.c').exists(), 'scoped check-in gate missing')
        with tempfile.TemporaryDirectory() as tmp:
            source = pathlib.Path(tmp) / 'harness.c'
            source.write_text(HARNESS)
            binary = pathlib.Path(tmp) / 'test'
            subprocess.run(['cc', '-std=c99', '-Wall', '-Wextra', '-Wno-unused-parameter',
                            '-I', str(HERE), str(source), '-o', str(binary)], check=True)
            result = subprocess.run([str(binary)], capture_output=True, text=True)
            self.assertEqual(result.returncode, 0, result.stderr)
            print(result.stdout.strip())

if __name__ == '__main__':
    unittest.main()
