"""Run actual audit-token whitelist/CDHASH branch with kernel lifecycle doubles.

Only unavailable proc/vnode/copyout services are controlled. Production branch
statements and whitelist are extracted unchanged. The separate page test runs
the real signature parser and software SHA-1. Set LEO_CSOPS_SOURCE to run this
same behavioral suite against a saved pre-change source.
"""
import ctypes
import os
from pathlib import Path
import subprocess
import tempfile
import unittest


ROOT = Path(__file__).resolve().parents[3]
SOURCE = Path(os.environ.get("LEO_CSOPS_SOURCE", ROOT / "xnu/bsd/kern/kern_proc.c"))
PIN = bytes.fromhex("a8d11673e9823b381811fccbc79e0e6919abf232")


def extracted_source():
    source = SOURCE.read_text()
    whitelist = source[source.index("int \ncsops_audittoken("):
                       source.index("\n#if defined(BOARD_CONFIG_QSD8250_LEO)\n/* run13")]
    internal = source[source.index("csops_internal(pid_t pid, int ops, user_addr_t uaddr,"):
                      source.index("\nint\nproc_iterate(")]
    # Select from the implementation, not the forward declaration.
    internal = internal[internal.index("\n{"):]
    branch_start = internal.rindex("case CS_OPS_CDHASH:")
    branch = internal[branch_start:
                      internal.index("case CS_OPS_ENTITLEMENTS_BLOB:", branch_start)]
    prefix = r"""
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <sys/types.h>
#define BOARD_CONFIG_QSD8250_LEO 1
#ifndef __unused
#define __unused
#endif
#ifndef USER_ADDR_NULL
#define USER_ADDR_NULL 0
#endif
#define NULLVP NULL
#define CS_VALID 1
#define SHA1_RESULTLEN 20
#define CS_OPS_PIDPATH 4
#define CS_OPS_CDHASH 5
#define CS_OPS_ENTITLEMENTS_BLOB 7
#define P_LINTRANSIT 0x40
#define P_LEXIT 0x08
#define ESRCH 3
#define EINVAL 22
#define EIO 5
#define ENOENT 2
#define EBADEXEC 85
#define EFAULT 14
#ifndef __APPLE__
typedef uintptr_t user_addr_t;
typedef size_t user_size_t;
#endif
typedef struct { unsigned int val[8]; } audit_token_t;
typedef struct vnode { int references, iocount; } *vnode_t;
typedef struct proc {
    int p_pid; unsigned int p_idversion, p_csflags, p_lflag;
    vnode_t p_textvp; off_t p_textoff;
} *proc_t;
struct csops_audittoken_args {
    pid_t pid; unsigned int ops; user_addr_t useraddr;
    user_size_t usersize; user_addr_t uaudittoken;
};
static struct vnode original, replacement;
static struct proc process;
static int scenario, locks, releases, copies, hash_calls, violations;
static const unsigned char digest[20] = {
    0xa8,0xd1,0x16,0x73,0xe9,0x82,0x3b,0x38,0x18,0x11,
    0xfc,0xcb,0xc7,0x9e,0x0e,0x69,0x19,0xab,0xf2,0x32
};
static void proc_lock(proc_t p) { if (locks) violations++; locks++; }
static void proc_unlock(proc_t p) { if (locks != 1) violations++; locks--; }
static void proc_rele(proc_t p) { releases++; }
static int vnode_ref(vnode_t vp) {
    if (locks != 1 || vp != &original) violations++;
    if (scenario == 6) return EIO;
    vp->references++; return 0;
}
static int vnode_getwithref(vnode_t vp) {
    if (locks || vp->references < 2) violations++;
    if (scenario == 7) return ENOENT;
    vp->iocount++;
    if (scenario == 19) process.p_textvp = &replacement;
    return 0;
}
static void vnode_rele(vnode_t vp) {
    if (locks) violations++;
    vp->references--;
}
static void vnode_put(vnode_t vp) {
    if (locks) violations++;
    vp->iocount--;
}
static int vn_getcdhash(vnode_t vp, off_t offset, unsigned char *hash) {
    if (locks || vp != &original || offset != 128) violations++;
    hash_calls++;
    if (scenario == 8) return EBADEXEC;
    memcpy(hash, digest, 20);
    switch (scenario) {
    case 9: process.p_idversion++; break;
    case 10: process.p_lflag |= P_LINTRANSIT; break;
    case 11: process.p_textvp = &replacement; break;
    case 12: process.p_textoff++; break;
    case 13: process.p_csflags &= ~CS_VALID; break;
    case 18: process.p_pid++; break;
    }
    return 0;
}
static int copyout(const void *from, user_addr_t to, size_t size) {
    if (locks) violations++;
    copies++;
    if (scenario == 14) return EFAULT;
    memcpy((void *)to, from, size); return 0;
}
static int csops_internal(pid_t pid, int ops, user_addr_t uaddr,
    user_size_t usersize, user_addr_t uaudittoken) {
    proc_t pt = &process;
    vnode_t tvp; off_t toff;
    audit_token_t token = *(audit_token_t *)uaudittoken;
    size_t usize = usersize;
    unsigned char cdhash[20];
    int error = 0;
    switch (ops) {
        EXTRACTED_BRANCH
        default: error = EINVAL; break;
    }
    proc_rele(pt);
    return error;
}
""".replace("EXTRACTED_BRANCH", branch)
    wrapper = r"""
void host_run(int which, int *state, unsigned char *out) {
    scenario = which;
    original.references = replacement.references = 1;
    original.iocount = replacement.iocount = 0;
    locks = releases = copies = hash_calls = violations = 0;
    process = (struct proc){20, 12, CS_VALID, 0, &original, 128};
    audit_token_t token = {{0, 501, 501, 501, 501, 20, 0, 12}};
    struct csops_audittoken_args args = {
        20, 5, (uintptr_t)out, 20, (uintptr_t)&token
    };
    switch (which) {
    case 1: token.val[5]++; break;
    case 2: token.val[7]++; break;
    case 3: process.p_lflag |= P_LINTRANSIT; break;
    case 4: process.p_csflags &= ~CS_VALID; break;
    case 5: process.p_textvp = NULL; break;
    case 15: process.p_lflag |= P_LEXIT; break;
    case 16: args.usersize = 19; break;
    case 17: args.uaudittoken = USER_ADDR_NULL; break;
    case 20: args.ops = 1; break;
    }
    memset(out, 0xcd, 20);
    state[0] = csops_audittoken(NULL, &args, NULL);
    state[1] = original.references;
    state[2] = original.iocount;
    state[3] = locks;
    state[4] = releases;
    state[5] = copies;
    state[6] = hash_calls;
    state[7] = violations;
}
"""
    return prefix + whitelist + wrapper


class AuditCDHashTests(unittest.TestCase):
    @classmethod
    def setUpClass(cls):
        cls.temp = tempfile.TemporaryDirectory(prefix="leo-audit-hash-")
        source = Path(cls.temp.name) / "binding.c"
        library = source.with_suffix(".dylib")
        source.write_text(extracted_source())
        result = subprocess.run([os.environ.get("CC", "cc"), "-shared", "-fPIC",
                                 "-std=c99", "-Wall", "-Wextra", "-Wno-unused-parameter",
                                 "-Wno-unused-variable", "-Wno-unused-function",
                                 str(source), "-o", str(library)], capture_output=True, text=True)
        if result.returncode:
            raise RuntimeError(result.stderr)
        cls.lib = ctypes.CDLL(str(library))
        cls.lib.host_run.argtypes = [ctypes.c_int, ctypes.c_void_p, ctypes.c_void_p]

    @classmethod
    def tearDownClass(cls):
        cls.temp.cleanup()

    def run_case(self, scenario, expected_error):
        state = (ctypes.c_int * 8)()
        output = ctypes.create_string_buffer(20)
        self.lib.host_run(scenario, state, output)
        self.assertEqual(expected_error, state[0])
        self.assertEqual([1, 0, 0], list(state)[1:4], "unbalanced reference/iocount/lock")
        self.assertEqual(0, state[7], "kernel-service lifetime/locking contract violated")
        self.assertEqual(0 if scenario in (17, 20) else 1, state[4],
                         "unexpected process-query release count")
        if expected_error:
            self.assertEqual(b"\xcd" * 20, output.raw, "denied query exposed a hash")
        else:
            self.assertEqual(PIN, output.raw)
        return state

    def test_good_token_returns_hash_with_balanced_references(self):
        state = self.run_case(0, 0)
        self.assertEqual([1, 1], list(state)[5:7])

    def test_wrong_identity_or_exec_transition_is_denied(self):
        for scenario in (1, 2, 3, 15):
            with self.subTest(scenario=scenario):
                state = self.run_case(scenario, 3)
                self.assertEqual(0, state[6])

    def test_invalid_signature_missing_vnode_or_wrong_size_is_denied(self):
        for scenario in (4, 5, 16):
            with self.subTest(scenario=scenario):
                state = self.run_case(scenario, 22)
                self.assertEqual(0, state[6])

    def test_external_service_errors_release_acquired_references(self):
        for scenario, error in ((6, 5), (7, 2), (8, 85), (14, 14)):
            with self.subTest(scenario=scenario):
                self.run_case(scenario, error)

    def test_exec_or_identity_change_during_lookup_is_denied(self):
        for scenario in (9, 10, 11, 12, 13, 18, 19):
            with self.subTest(scenario=scenario):
                state = self.run_case(scenario, 3)
                self.assertEqual(0, state[5])

    def test_null_token_and_mutating_operation_are_rejected(self):
        for scenario in (17, 20):
            with self.subTest(scenario=scenario):
                self.run_case(scenario, 22)


if __name__ == "__main__":
    unittest.main(verbosity=2)
