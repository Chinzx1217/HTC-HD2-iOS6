"""Exercise the real bounded queue writer, including shared-header mutation.

The producer must never address memory using consumer-owned tail/queueSize.
The barrier callback models the real acquire/release boundaries and permits
deterministic mutation between the captured head and publication.
"""
from pathlib import Path
import subprocess
import tempfile
import unittest


HEADER = (Path(__file__).resolve().parents[3] /
          "xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/IOS7LeoTouchQueue.h")

HARNESS = r'''
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include "IOS7LeoTouchQueue.h"
struct Fixture {
    uint8_t before[32], entries[4096], after[32];
    volatile uint32_t head, tail, sharedSize;
    uint32_t privateTail;
    uint8_t payload[224];
    unsigned barriers, notifications;
    bool mutate, drain, publicationOrdered;
};
static void barrier(void *cookie) {
    Fixture *f=(Fixture *)cookie;
    ++f->barriers;
    if (f->barriers==1 && f->mutate) {
        f->head=0xffffffffU;f->tail=0xfffffffcU;f->sharedSize=0xffffffffU;
    }
    if (f->barriers==2) {
        uint32_t entrySize=0;
        memcpy(&entrySize,f->entries,4);
        f->publicationOrdered=(entrySize==224 &&
            memcmp(f->entries+4,f->payload,224)==0 && f->privateTail==0);
        if(f->drain)f->head=f->privateTail;
    }
}
static void notify(void *cookie) {
    ++((Fixture *)cookie)->notifications;
}
static void reset(Fixture *f) {
    memset(f,0,sizeof(*f));memset(f->before,0x5a,32);memset(f->after,0xa5,32);
    memset(f->entries,0xcc,4096);memset(f->payload,0x71,224);f->sharedSize=4096;
}
static bool enqueue(Fixture *f,unsigned size=224) {
    return leo_touch_queue_enqueue(&f->head,&f->tail,f->entries,&f->privateTail,
        f->payload,size,barrier,notify,f);
}
#define REQUIRE(x) do {if(!(x)){fprintf(stderr,"case %d line %d: %s\n",mode,__LINE__,#x);return 1;}}while(0)
int main(int argc,char **argv) {
    int mode=argc>1?atoi(argv[1]):0;
    Fixture f;reset(&f);
    if(mode==0) { // empty: complete entry before publishing its end
        REQUIRE(enqueue(&f));REQUIRE(f.tail==228 && f.privateTail==228);
        REQUIRE(f.notifications==1 && f.barriers==2 && f.publicationOrdered);
        uint32_t size=0;memcpy(&size,f.entries,4);REQUIRE(size==224);
        REQUIRE(memcmp(f.entries+4,f.payload,224)==0);
    } else if(mode==1) { // full queue: no payload, tail, or notification change
        f.privateTail=f.tail=4096;
        REQUIRE(!enqueue(&f));REQUIRE(f.privateTail==4096 && f.tail==4096);
        REQUIRE(f.notifications==0 && f.entries[0]==0xcc);
        f.privateTail=f.tail=100;f.head=328;
        REQUIRE(!enqueue(&f));REQUIRE(f.privateTail==100 && f.tail==100);
    } else if(mode==2) { // wrap: native four-byte size sentinel at old tail
        f.privateTail=f.tail=4000;f.head=512;
        REQUIRE(enqueue(&f));REQUIRE(f.privateTail==228 && f.tail==228);
        uint32_t sentinel=0;memcpy(&sentinel,f.entries+4000,4);REQUIRE(sentinel==224);
        REQUIRE(memcmp(f.entries+4,f.payload,224)==0 && f.notifications==0);
    } else if(mode==3) { // end-boundary wrap needs no out-of-bounds sentinel
        f.privateTail=f.tail=f.head=4096;
        REQUIRE(enqueue(&f));REQUIRE(f.privateTail==228 && f.tail==228 && f.notifications==1);
    } else if(mode==4) { // cannot wrap into unread bytes at the beginning
        f.privateTail=f.tail=4000;f.head=228;
        REQUIRE(!enqueue(&f));REQUIRE(f.entries[0]==0xcc && f.entries[4000]==0xcc);
        REQUIRE(f.privateTail==4000 && f.tail==4000 && f.notifications==0);
    } else if(mode==5) { // invalid head never causes a kernel write
        const uint32_t bad[]={1,4097,0xfffffffcU,0xffffffffU};
        for(unsigned i=0;i<4;++i) {
            reset(&f);f.head=bad[i];REQUIRE(!enqueue(&f));
            REQUIRE(f.tail==0 && f.privateTail==0 && f.entries[0]==0xcc && !f.notifications);
        }
    } else if(mode==6) { // shared tail/size do not control producer capacity or addresses
        const uint32_t bad[]={0,4,4096,4097,0xfffffffcU,0xffffffffU};
        for(unsigned i=0;i<6;++i) {
            reset(&f);f.tail=bad[i];f.sharedSize=bad[5-i];
            REQUIRE(enqueue(&f));REQUIRE(f.privateTail==228 && f.tail==228);
            REQUIRE(memcmp(f.entries+4,f.payload,224)==0 && f.notifications==1);
        }
    } else if(mode==7) { // shared metadata changes after snapshot cannot move the write
        f.mutate=true;REQUIRE(enqueue(&f));
        REQUIRE(f.privateTail==228 && f.tail==228 && f.head==0xffffffffU);
        REQUIRE(memcmp(f.entries+4,f.payload,224)==0 && f.notifications==1);
    } else if(mode==8) { // consumer drains during write: preserve wakeup semantics
        f.privateTail=f.tail=228;f.head=0;f.drain=true;
        REQUIRE(enqueue(&f));REQUIRE(f.privateTail==456 && f.tail==456 && f.notifications==1);
        REQUIRE(memcmp(f.entries+232,f.payload,224)==0);
    } else if(mode==9) { // malformed producer payload/internal state fail closed
        REQUIRE(!enqueue(&f,0));REQUIRE(!enqueue(&f,223));
        REQUIRE(!enqueue(&f,4096));REQUIRE(!enqueue(&f,0xffffffffU));
        f.privateTail=4097;REQUIRE(!enqueue(&f));f.privateTail=1;REQUIRE(!enqueue(&f));
        REQUIRE(f.tail==0 && f.entries[0]==0xcc && !f.notifications);
    } else if(mode==10) { // finish exactly at capacity with a valid final entry
        f.privateTail=f.tail=3868;f.head=0;
        REQUIRE(enqueue(&f));REQUIRE(f.privateTail==4096 && f.tail==4096);
        REQUIRE(memcmp(f.entries+3872,f.payload,224)==0 && f.notifications==0);
    }
    for(unsigned i=0;i<32;++i)REQUIRE(f.before[i]==0x5a && f.after[i]==0xa5);
    return 0;
}
'''


class TouchQueueTests(unittest.TestCase):
    def compile_word(self, word, target=None):
        with tempfile.TemporaryDirectory(prefix="hd2-touch-word-") as tmp:
            source = Path(tmp) / "word.cpp"
            source.write_text(f'''#include "{HEADER}"
typedef {word} QueueWord;
static void barrier(void *) {{}}
static void notify(void *) {{}}
bool exercise() {{
 volatile QueueWord head=0,tail=0;
 QueueWord producer=0;
 uint8_t entries[4096],payload[224]={{0}};
 return leo_touch_queue_enqueue(&head,&tail,entries,&producer,payload,224,
     barrier,notify,0);
}}
''')
            command = ["xcrun", "clang++", "-std=c++98", "-ffreestanding",
                       "-fsyntax-only", "-Wall", "-Wextra", "-Werror"]
            if target:
                command += ["-target", target]
            return subprocess.run(command + [str(source)], capture_output=True, text=True)

    def test_accepts_native_arm32_unsigned_long_without_pointer_casts(self):
        result = self.compile_word("unsigned long", "armv7-none-eabi")
        self.assertEqual(result.returncode, 0, result.stderr)

    def test_rejects_64_bit_queue_words(self):
        result = self.compile_word("uint64_t")
        self.assertNotEqual(result.returncode, 0, "64-bit queue words must fail compilation")

    def test_actual_writer_bounds_wrap_publication_and_hostile_metadata(self):
        self.assertTrue(HEADER.is_file(), "bounded touch queue writer is missing")
        with tempfile.TemporaryDirectory(prefix="hd2-touch-queue-") as tmp:
            root = Path(tmp)
            source, binary = root / "queue.cpp", root / "queue"
            source.write_text(HARNESS)
            subprocess.run(["xcrun", "clang++", "-std=c++11", "-Wall", "-Wextra",
                            "-Werror", "-fsanitize=address,undefined", "-I", str(HEADER.parent),
                            str(source), "-o", str(binary)], check=True)
            for case in range(11):
                with self.subTest(case=case):
                    result = subprocess.run([str(binary), str(case)], capture_output=True, text=True)
                    self.assertEqual(result.returncode, 0, result.stderr)


if __name__ == "__main__":
    unittest.main(verbosity=2)
