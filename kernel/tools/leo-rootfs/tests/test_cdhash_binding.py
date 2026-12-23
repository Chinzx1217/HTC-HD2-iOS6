"""Exercise the kernel's actual CD/page validation with its ARM software SHA-1.

The host adapter supplies in-memory pages and an already mapped signature; it
does not emulate VM faults, physical mappings, MAC policies, or hardware SHA-1.
Private Apple fixtures stay outside the repository. Set LEO_IOS6_ROOTFS to the
original extracted/mounted root filesystem when running elsewhere.
"""

import ctypes
import os
from pathlib import Path
import re
import struct
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[3]
ROOTFS = Path(os.environ.get("LEO_IOS6_ROOTFS", "/Volumes/BrightonMaps10B500.N88OS"))
SPRINGBOARD_CDHASH = bytes.fromhex("a8d11673e9823b381811fccbc79e0e6919abf232")


def macho_fixture(path):
    image = path.read_bytes()
    if struct.unpack_from("<I", image)[0] != 0xFEEDFACE:
        raise ValueError("expected original thin ARM Mach-O")
    offset = 28
    for _ in range(struct.unpack_from("<I", image, 16)[0]):
        command, size = struct.unpack_from("<II", image, offset)
        if command == 29:
            start, length = struct.unpack_from("<II", image, offset + 8)
            signature = image[start:start + length]
            for index in range(struct.unpack_from(">I", signature, 8)[0]):
                slot, at = struct.unpack_from(">II", signature, 12 + index * 8)
                if slot == 0:
                    cd_length = struct.unpack_from(">I", signature, at + 4)[0]
                    directory = signature[at:at + cd_length]
                    slots, limit = struct.unpack_from(">II", directory, 28)
                    return image, signature, directory, slots, limit
        offset += size
    raise ValueError("missing primary embedded CodeDirectory")


def host_source(board=True):
    """Compile production navigation/page functions and CD digest statements.

    SHA-1 uses the repository implementation, not Python's expected-value
    calculation. Only kernel API/types irrelevant to mapped host pages are
    adapted, and any attempt to enter the VM mapping branch fails closed.
    """
    source = (ROOT / "xnu/bsd/kern/ubc_subr.c").read_text()
    navigation = source[source.index("static boolean_t\ncs_valid_range("):
                        source.index("/*\n * CODESIGNING\n * End of routines")]
    pages = source[source.index("unsigned long cs_validate_page_no_hash"):
                   source.index("int\nubc_cs_getcdhash(")]
    digest = source[source.index("blob->csb_flags = ntohl(cd->flags) | CS_VALID;"):
                    source.index("\n\t}\n\n\t/*\n\t * Let policy module")]
    proc_source = (ROOT / "xnu/bsd/kern/kern_proc.c").read_text()
    invalid_page = proc_source[proc_source.index("int\ncs_invalid_page("):
                               proc_source.index("\nvoid \nproc_setregister(")]
    sha_header = (ROOT / "xnu/libkern/libkern/crypto/sha1.h").read_text()
    sha_source = (ROOT / "xnu/libkern/crypto/localcrypto_sha1.c").read_text()
    sha_source = re.sub(r"^#include .*\n", "", sha_source, flags=re.MULTILINE)
    prefix = r"""
#include <arpa/inet.h>
#include <assert.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/types.h>
typedef int boolean_t, Boolean, kern_return_t;
#define TRUE 1
#define FALSE 0
#define PAGE_SHIFT 12
#define PAGE_SIZE 4096
#define PAGE_MASK 4095
#define KERN_SUCCESS 0
#define CS_VALID 1
#define CS_HARD 0x100
#define CS_KILL 0x200
#define CS_KILLED 0x10000
#define SIGKILL 9
#define XNU_KERNEL_PRIVATE 1
static int OSCompareAndSwapPtr(void *old, void *value, void *volatile *at) {
    if (*at != old) return 0; *at = value; return 1;
}
#define panic(...) abort()
"""
    if board:
        prefix += "#define BOARD_CONFIG_QSD8250_LEO 1\n"
    adapter = r"""
#undef memset
#undef memcpy
typedef void *memory_object_t;
typedef uint64_t memory_object_offset_t;
typedef uintptr_t vm_offset_t, vm_size_t;
#define CAST_DOWN(type, value) ((type)(value))
#define atop(value) ((value) >> PAGE_SHIFT)
#define round_page(value) (((value) + PAGE_MASK) & ~PAGE_MASK)
#define VM_FLAGS_ANYWHERE 0
#define VM_PROT_READ 1
#define VM_INHERIT_NONE 0
static void *kernel_map;
static int cs_debug;
struct cs_blob {
    struct cs_blob *csb_next;
    off_t csb_base_offset, csb_start_offset, csb_end_offset;
    vm_offset_t csb_mem_kaddr, csb_mem_offset, csb_mem_size;
    void *csb_mem_handle;
    unsigned char csb_sha1[20];
    unsigned int csb_flags;
};
/* Unexpected kernel-only mapping is rejected, never simulated successfully. */
static kern_return_t vm_map(void *map, vm_offset_t *at, vm_size_t size,
    int mask, int flags, void *handle, int offset, int copy, int prot,
    int maxprot, int inherit) { return -1; }
typedef uint64_t addr64_t;
struct proc { unsigned int p_csflags; int p_pid; char p_comm[16]; };
static struct proc host_process;
static int cs_force_kill, cs_force_hard, host_proc_locks;
static unsigned long cs_procs_killed, cs_procs_invalidated;
static struct proc *current_proc(void) { return &host_process; }
static void proc_lock(struct proc *p) { assert(host_proc_locks++ == 0); }
static void proc_unlock(struct proc *p) { assert(--host_proc_locks == 0); }
static void psignal(struct proc *p, int signal) { abort(); }
"""
    wrapper = r"""
static int host_prepare(struct cs_blob *blob, const void *signature, size_t length) {
    const CS_CodeDirectory *cd = findCodeDirectory(signature,
        (char *)signature, (char *)signature + length);
    SHA1_CTX sha1ctxt;
    const unsigned char *sha1_base;
    int sha1_size;
    if (!cd) return -1;
    DIGEST_STATEMENTS
    return 0;
}
int host_cdhash(const void *signature, size_t length, unsigned char *out) {
    struct cs_blob storage = {0}, *blob = &storage;
    if (host_prepare(blob, signature, length)) return -1;
    memcpy(out, blob->csb_sha1, 20);
    return 0;
}
int host_flags(const void *signature, size_t length) {
    struct cs_blob blob = {0};
    if (host_prepare(&blob, signature, length)) return -1;
    return blob.csb_flags;
}
int host_validate(const void *signature, size_t length, uint64_t offset,
    const void *page) {
    struct cs_blob blob = {0};
    boolean_t tainted = FALSE, validated;
    if (host_prepare(&blob, signature, length)) return -1;
    blob.csb_mem_kaddr = (uintptr_t)signature;
    blob.csb_mem_size = length;
    validated = cs_validate_page(&blob, NULL, offset, page, &tainted);
    return validated | (tainted << 1);
}
int host_access(const void *signature, size_t length, uint64_t offset,
    const void *page, unsigned int *result_flags) {
    int result = host_validate(signature, length, offset, page);
    int rejected = 0;
    if (result < 0) return -1;
    host_process.p_csflags = host_flags(signature, length);
    /* vm_fault_enter sends a tainted page to this actual production policy. */
    if (result & 2) rejected = cs_invalid_page(offset);
    *result_flags = host_process.p_csflags;
    assert(host_proc_locks == 0);
    return rejected;
}
""".replace("DIGEST_STATEMENTS", digest)
    return (prefix + sha_header + sha_source + adapter + navigation + pages +
            invalid_page + wrapper)


class CDHashBindingTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        paths = [ROOTFS / "System/Library/CoreServices/SpringBoard.app/SpringBoard",
                 ROOTFS / "usr/libexec/backboardd"]
        if not all(path.is_file() for path in paths):
            raise RuntimeError("original iOS 6 fixtures unavailable; set LEO_IOS6_ROOTFS")
        cls.springboard, cls.backboardd = map(macho_fixture, paths)
        cls.temp = tempfile.TemporaryDirectory(prefix="leo-cdhash-host-")
        cls.libs = []
        for index, board in enumerate((True, False)):
            source = Path(cls.temp.name) / f"validation-{index}.c"
            library = source.with_suffix(".dylib")
            source.write_text(host_source(board))
            subprocess.run([os.environ.get("CC", "cc"), "-shared", "-fPIC", "-O0",
                            "-Wno-format", "-o", str(library), str(source)], check=True,
                           capture_output=True, text=True)
            lib = ctypes.CDLL(str(library))
            lib.host_cdhash.argtypes = [ctypes.c_void_p, ctypes.c_size_t, ctypes.c_void_p]
            lib.host_flags.argtypes = [ctypes.c_void_p, ctypes.c_size_t]
            lib.host_validate.argtypes = [ctypes.c_void_p, ctypes.c_size_t,
                                         ctypes.c_uint64, ctypes.c_void_p]
            lib.host_access.argtypes = [ctypes.c_void_p, ctypes.c_size_t,
                                       ctypes.c_uint64, ctypes.c_void_p, ctypes.c_void_p]
            cls.libs.append(lib)

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def validate(self, fixture, page, mutate=False, board=True):
        image, signature, _, _, limit = fixture
        offset = page * 4096
        payload = bytearray(image[offset:min(offset + 4096, limit)])
        if mutate:
            payload[0] ^= 1
        page_buffer = ctypes.create_string_buffer(bytes(payload), 4096)
        sig_buffer = ctypes.create_string_buffer(signature)
        return self.libs[0 if board else 1].host_validate(
            sig_buffer, len(signature), offset, page_buffer)

    def test_original_cdhash_is_exposed(self):
        # Catches the existing zero-CDHASH fallback or wrong hash input/length.
        signature = self.springboard[1]
        result = ctypes.create_string_buffer(20)
        self.assertEqual(0, self.libs[0].host_cdhash(
            ctypes.create_string_buffer(signature), len(signature), result))
        self.assertEqual(SPRINGBOARD_CDHASH, result.raw)

    def test_only_pinned_springboard_load_enforces_hard(self):
        for fixture, board, expected in ((self.springboard, True, 0x103),
                                         (self.backboardd, True, 0x003),
                                         (self.springboard, False, 0x003)):
            with self.subTest(board=board, pinned=fixture is self.springboard):
                signature = fixture[1]
                self.assertEqual(expected, self.libs[0 if board else 1].host_flags(
                    ctypes.create_string_buffer(signature), len(signature)))

    def test_late_mutated_springboard_page_cannot_execute(self):
        # Detects valid check-in followed by faulting a previously unused,
        # altered page that carries a copied original CodeDirectory.
        image, signature, _, slots, limit = self.springboard
        for page in (0, 1, slots - 1):
            with self.subTest(page=page):
                offset = page * 4096
                payload = bytearray(image[offset:min(offset + 4096, limit)])
                payload[0] ^= 1
                flags = ctypes.c_uint()
                self.assertEqual(1, self.libs[0].host_access(
                    ctypes.create_string_buffer(signature), len(signature), offset,
                    ctypes.create_string_buffer(bytes(payload), 4096), ctypes.byref(flags)))
                self.assertEqual(0x103, flags.value, "rejected page must retain process validity")

    def test_all_original_springboard_pages_validate(self):
        for page in range(self.springboard[3]):
            with self.subTest(page=page):
                self.assertEqual(1, self.validate(self.springboard, page))

    def test_mutated_springboard_pages_are_tainted(self):
        # Catches accepting copied original signature metadata over altered code,
        # including the partial last page, rather than just changing the pin.
        for page in (0, 1, self.springboard[3] - 1):
            with self.subTest(page=page):
                self.assertEqual(3, self.validate(self.springboard, page, mutate=True))

    def test_other_images_retain_existing_page_behavior(self):
        self.assertEqual(1, self.validate(self.backboardd, 0, mutate=True))

    def test_other_boards_retain_existing_page_behavior(self):
        self.assertEqual(1, self.validate(self.springboard, 0, mutate=True, board=False))

    def test_wrong_cdhash_does_not_claim_pinned_validation(self):
        image, signature, directory, slots, limit = self.springboard
        changed = bytearray(signature)
        # Change signing identifier to leave page hashes intact but change CDHASH.
        cd_offset = struct.unpack_from(">I", signature, 16)[0]
        identifier_offset = struct.unpack_from(">I", directory, 20)[0]
        changed[cd_offset + identifier_offset] ^= 1
        fixture = image, bytes(changed), directory, slots, limit
        self.assertEqual(1, self.validate(fixture, 0, mutate=True))


if __name__ == "__main__":
    unittest.main(verbosity=2)
