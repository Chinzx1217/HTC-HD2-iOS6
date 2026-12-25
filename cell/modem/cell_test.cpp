// PC test of IOS6LeoCell.h and leo_cell_ppp.h against a made-up modem that works on the same shared memory from its side:
// SMD channels DS and DATA1, an AT interpreter and the network's end of a PPP. The SMD part of the kernel file comes in as audio_part.inc
// (cut out by check.py). All names, numbers and addresses are invented. One scenario per run: cell_test.exe NAME
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#define KERNEL 1
typedef uint32_t UInt32; typedef int wait_result_t; typedef void *thread_t; typedef uint64_t AbsoluteTime;
#define THREAD_NULL 0
#define THREAD_UNINT 0
#define KERN_SUCCESS 0
#define IOS6_LEO_BACKGROUND_THREAD_PRIORITY 31
enum { kMillisecondScale = 1000000 };
struct IOLock { int held; }; struct IORecursiveLock { int depth; };
struct IOMemoryDescriptor; struct IOMemoryMap; struct IOBufferMemoryDescriptor;
static std::vector<IOLock *> locks; static IORecursiveLock theRpc;
[[noreturn]] static void fail(const char *f, ...) { va_list a; va_start(a, f); printf("FAIL "); vprintf(f, a); puts(""); exit(1); }
static IOLock *IOLockAlloc() { locks.push_back(new IOLock()); return locks.back(); }
static bool IOLockTryLock(IOLock *l) { if (l->held) return false; l->held = 1; return true; }
static void IOLockLock(IOLock *l) { if (l->held) fail("deadlock"); l->held = 1; }
static void IOLockUnlock(IOLock *l) { if (!l->held) fail("unlock"); l->held = 0; }
static IORecursiveLock *IORecursiveLockAlloc() { return &theRpc; }
static bool IORecursiveLockTryLock(IORecursiveLock *l) { l->depth++; return true; }
static void IORecursiveLockLock(IORecursiveLock *l) { l->depth++; }
static void IORecursiveLockUnlock(IORecursiveLock *l) { l->depth--; }
static uint64_t clockNs = 1000000000ULL, stopAt; static bool idle;
struct Stop {};
static uint64_t now_ns() { return clockNs; }
static void peer(); static void script();
static unsigned long wakes;
static void pass(uint64_t ns) // time goes on in steps of 1 ms; the modem and the test's script act in between
{
    for (uint64_t end = clockNs + ns; clockNs < end;) { clockNs += end - clockNs < 1000000 ? end - clockNs : 1000000; peer(); }
    if (clockNs >= stopAt) throw Stop();
}
static void nothing_held() { for (auto l : locks) if (l->held) fail("sleeping with a lock held"); }
static void IOSleep(unsigned ms) { nothing_held(); pass(ms * 1000000ULL); }
static bool *wakeFlag;
static void IOLockWakeup(IOLock *, void *, bool) {}
static int doze(IOLock *l, void *event, uint64_t until)
{
    l->held = 0; nothing_held(); wakes++;
    do { pass(1000000); script(); } while (clockNs < until && !*(bool *)event);
    l->held = 1; return 0;
}
static int IOLockSleep(IOLock *l, void *event, int) { idle = true; return doze(l, event, ~0ULL); }
static void clock_interval_to_deadline(uint32_t n, uint32_t scale, uint64_t *t) { *t = clockNs + (uint64_t)n * scale; }
static int IOLockSleepDeadline(IOLock *l, void *event, AbsoluteTime until, int) { return doze(l, event, until); }
static std::string console;
static void IOLog(const char *f, ...) { char t[500]; va_list a; va_start(a, f); vsnprintf(t, sizeof t, f, a); console += t; if (getenv("V")) printf("%s", t); }
static void bzero_(void *p, size_t n) { memset(p, 0, n); }
#define bzero bzero_
static void *IOMalloc(size_t n) { return malloc(n); }
static int mode = 2;
static bool PE_parse_boot_argn(const char *n, int *v, unsigned) { if (!strcmp(n, "leo_cell")) { *v = mode; return mode != 0; } if (!strcmp(n, "leo_modem")) { *v = 1; return true; } return false; }
static bool OSCompareAndSwap(UInt32 a, UInt32 b, volatile UInt32 *p) { if (*p != a) return false; *p = b; return true; }
static void (*started)(void *, wait_result_t);
static int kernel_thread_start_priority(void (*f)(void *, wait_result_t), void *, int, thread_t *) { started = f; return 0; }
static void thread_deallocate(thread_t) {}
static void thread_terminate_self() {}
#if !defined(strlcpy)
static size_t my_strlcpy(char *d, const char *s, size_t n) { size_t i = 0; for (; i + 1 < n && s[i]; i++) d[i] = s[i]; d[i] = 0; return strlen(s); }
#define strlcpy my_strlcpy
#endif
// MD5 (RFC 1321) with the kernel's call names; checked below against the RFC's own examples
struct MD5_CTX { std::string s; };
static void MD5Init(MD5_CTX *c) { c->s.clear(); }
static void MD5Update(MD5_CTX *c, const void *p, unsigned n) { c->s.append((const char *)p, n); }
static void MD5Final(unsigned char out[16], MD5_CTX *c)
{
    static const uint32_t K[64] = {
        0xd76aa478,0xe8c7b756,0x242070db,0xc1bdceee,0xf57c0faf,0x4787c62a,0xa8304613,0xfd469501,0x698098d8,0x8b44f7af,0xffff5bb1,0x895cd7be,0x6b901122,0xfd987193,0xa679438e,0x49b40821,
        0xf61e2562,0xc040b340,0x265e5a51,0xe9b6c7aa,0xd62f105d,0x02441453,0xd8a1e681,0xe7d3fbc8,0x21e1cde6,0xc33707d6,0xf4d50d87,0x455a14ed,0xa9e3e905,0xfcefa3f8,0x676f02d9,0x8d2a4c8a,
        0xfffa3942,0x8771f681,0x6d9d6122,0xfde5380c,0xa4beea44,0x4bdecfa9,0xf6bb4b60,0xbebfbc70,0x289b7ec6,0xeaa127fa,0xd4ef3085,0x04881d05,0xd9d4d039,0xe6db99e5,0x1fa27cf8,0xc4ac5665,
        0xf4292244,0x432aff97,0xab9423a7,0xfc93a039,0x655b59c3,0x8f0ccc92,0xffeff47d,0x85845dd1,0x6fa87e4f,0xfe2ce6e0,0xa3014314,0x4e0811a1,0xf7537e82,0xbd3af235,0x2ad7d2bb,0xeb86d391};
    static const int S[4][4] = {{7,12,17,22},{5,9,14,20},{4,11,16,23},{6,10,15,21}};
    std::string m = c->s; uint64_t bits = m.size() * 8; m += (char)0x80; while (m.size() % 64 != 56) m += (char)0; m.append((char *)&bits, 8);
    uint32_t h[4] = {0x67452301, 0xefcdab89, 0x98badcfe, 0x10325476};
    for (size_t o = 0; o < m.size(); o += 64) {
        uint32_t w[16], a = h[0], b = h[1], x = h[2], d = h[3]; memcpy(w, m.data() + o, 64);
        for (int i = 0; i < 64; i++) {
            uint32_t f; int g;
            if (i < 16) { f = (b & x) | (~b & d); g = i; } else if (i < 32) { f = (d & b) | (~d & x); g = (5 * i + 1) & 15; }
            else if (i < 48) { f = b ^ x ^ d; g = (3 * i + 5) & 15; } else { f = x ^ (b | ~d); g = 7 * i & 15; }
            f += a + K[i] + w[g]; a = d; d = x; x = b; int s = S[i / 16][i & 3]; b += f << s | f >> (32 - s);
        }
        h[0] += a; h[1] += b; h[2] += x; h[3] += d;
    }
    memcpy(out, h, 16);
}
static uint32_t csrRegs[1024]; static uint8_t *ram;
static bool map_hardware();
static bool smsm_announce();
#include "audio_part.inc"
static bool map_hardware() { smem = ram; csr = csrRegs; dmaVA = ram; return true; }
static bool smsm_announce() { uint32_t s = 0, o = smem_item(SMEM_SMSM_STATE, &s); sw32(o, 0x129); return true; }
#include "IOS6LeoModem.h"
#include "IOS6LeoCell.h"
#ifdef CALLS // the tree with calls\kernel\apply.py on it
static void call_bytes(const uint8_t *, uint32_t) {} static bool call_line(const char *) { return false; } static unsigned call_step() { return CELL_FOREVER; }
#endif

// ---- shared memory, the modem's side ----
static uint32_t g(uint32_t o) { uint32_t v; memcpy(&v, ram + o, 4); return v; }
static void p(uint32_t o, uint32_t v) { memcpy(ram + o, &v, 4); }
struct End { uint32_t ours, theirs, in, out, size; std::string rx, tx; bool exists, opened, packet; };
static End ds, data; static uint32_t heap = 0x3000;
static uint32_t item(uint32_t id, uint32_t n) { uint32_t e = 0xd0 + id * 16; p(e, 1); p(e + 4, heap); p(e + 8, n); uint32_t o = heap; heap += (n + 7) & ~7U; return o; }
static void channel(End &c, unsigned slot, const char *name, uint32_t cid, uint32_t type, uint32_t fifo)
{
    uint32_t t = g(0xd0 + 13 * 16 + 4) + slot * 32; strcpy((char *)ram + t, name); p(t + 20, cid); p(t + 24, type); p(t + 28, 1);
    uint32_t s = item(14 + cid, 40), f = item(338 + cid, fifo * 2);
    c.theirs = s; c.ours = s + 20; c.in = f; c.out = f + fifo; c.size = fifo; c.exists = true; c.packet = type == 0x200; p(c.ours, 1);
}
static bool slowReader;
static void step(End &c)
{
    if (!c.exists) return;
    uint32_t l = g(c.theirs), o = g(c.ours);
    if (l == 1 && o != 2) { p(c.ours, 2); p(c.ours + 16, 0); p(c.theirs + 12, 0); c.rx.clear(); c.tx.clear(); c.opened = true; return; }
    if (l == 0 && o == 2) { p(c.ours, 1); c.opened = false; return; }
    if (l != 2 || o != 2) return;
    uint32_t h = g(c.theirs + 16), t = g(c.theirs + 12), take = slowReader && &c == &data ? 40 : 1U << 20;
    if (h >= c.size || t >= c.size) fail("ring index");
    std::string raw; static std::map<End *, std::string> part;
    while (t != h && take--) { raw += (char)ram[c.in + t]; t = (t + 1) & (c.size - 1); }
    p(c.theirs + 12, t);
    if (!c.packet) c.rx += raw;
    else { std::string &s = part[&c]; s += raw; while (s.size() >= 20) { uint32_t n; memcpy(&n, s.data(), 4); if (s.size() < 20 + n) break; c.rx += s.substr(20, n); s.erase(0, 20 + n); } }
    while (!c.tx.empty()) {
        uint32_t oh = g(c.ours + 16), ot = g(c.ours + 12), room = c.size - 1 - ((oh - ot) & (c.size - 1)); size_t n = std::min<size_t>(c.tx.size(), 700);
        std::string s = c.tx.substr(0, n); if (c.packet) { uint32_t k = (uint32_t)n; s = std::string((char *)&k, 4) + std::string(16, 0) + s; }
        if (room < s.size()) { if (c.packet || !room) break; s = s.substr(0, room); n = room; }
        for (char b : s) { ram[c.out + oh] = b; oh = (oh + 1) & (c.size - 1); }
        p(c.ours + 16, oh); c.tx.erase(0, n);
    }
}

// ---- the modem ----
static std::string scene; static std::vector<std::string> all; static std::map<std::string, std::string> set_;
static uint64_t born; static bool attached; static std::vector<std::pair<uint64_t, std::string>> slowly; static int cfun = 1, dials, hangups; static bool deregistered; static std::string stored = "old.example"; static uint64_t answerAt; static std::string later;
static bool is(const char *s) { return scene == s; }
static void line(const std::string &s) { ds.tx += "\r\n" + s + "\r\n"; }
static void ppp_reset(); static bool online;
typedef std::string S0; static bool sentAuto;
static bool waiting; static int stops;
static void at(const std::string &c)
{
    all.push_back(c); ds.tx += c + "\r";
    ds.tx += "\r\n+CLIP: \"0123456789012\",129\r\n+CMT: \"+0123456789012\"\r\nprivate words\r\n";
    bool on = cfun == 1; double age = (clockNs - born) / 1e9;
    if (is("late") && c == "AT+CPIN?") { static int n; if (!n++) { slowly.push_back({clockNs + 8300000000ULL, "\r\n+CPIN: READY\r\n\r\nOK\r\n"}); return; } }
    if (is("nopower") && c == "AT+CPIN?" && !cfun) { line("+CME ERROR: 10"); return; }
    if (is("locked") && c == "AT+CPIN?") { line("+CPIN: PH-NET PIN"); line("OK"); return; }
    if (is("locked2") && c == "AT+CPIN?") { line("+CME ERROR: 40"); return; }
    if (is("busy") && c == "AT+CPIN?" && age < 12) { line("+CME ERROR: 14"); return; }
    if (is("denied") && (c == "AT+CREG?" || c == "AT+CGREG?")) { line(c.substr(2, c.size() - 3) + ": 0,3"); line("OK"); return; }
    if (((is("searching") && age < 30) || is("nowhere")) && (c == "AT+CREG?" || c == "AT+CGREG?")) { line(c.substr(2, c.size() - 3) + ": 0,2"); line("OK"); return; }
    if (is("nowhere") && c == "AT+CSQ") { line("+CSQ: 99,99"); line("OK"); return; }
    if (is("attach") && c == "AT+CGREG?") { line(attached ? "+CGREG: 0,1" : "+CGREG: 0,0"); line("OK"); return; }
    if (is("attach") && c == "AT+CGATT=1") { attached = true; line("OK"); return; }
    if (is("attach") && c.rfind("AT+CGDCONT=1", 0) == 0 && c.find(",,0,0") != S0::npos) { line("ERROR"); return; }
    if (is("attach") && c == "AT+CGDCONT=1,\"IP\",\"test.apn-1\"") { stored = "test.apn-1"; line("OK"); return; }
    if (is("picked") && c == "AT+COPS?" && !sentAuto) { line("+COPS: 1,2,\"00101\""); line("OK"); return; }
    if (is("picked") && c == "AT+COPS=0") sentAuto = true;
    if (is("abort") && c == "AT+COPS?" && on) { line("+COPS: 2"); line("OK"); return; }
    if (is("abort") && c == "AT+COPS=0") { waiting = true; return; }
    if (c == "AT" || c == "AT+CMEE=1") line("OK");
    else if (c == "AT+CFUN?") { line("+CFUN: " + std::to_string(cfun)); line("OK"); }
    else if (c == "AT+CPIN?") { if (is("nosim")) line("+CME ERROR: 10"); else if (is("pin")) { line("+CPIN: SIM PIN"); line("OK"); } else { line("+CPIN: READY"); line("OK"); } }
    else if (c == "AT+CSQ") { line(on ? "+CSQ: 17,0" : "+CSQ: 99,99"); line("OK"); }
    else if (c == "AT+CREG?") { line(!on || deregistered ? "+CREG: 0,0" : "+CREG: 2,1,\"1A2B\",\"3C4D5E\""); line("OK"); }
    else if (c == "AT+CGREG?") { line(!on || deregistered || is("pin") ? "+CGREG: 0,0" : is("roaming") ? "+CGREG: 0,5" : "+CGREG: 0,1"); line("OK"); }
    else if (c == "AT+COPS?") { line(deregistered ? "+COPS: 2" : !on ? "+COPS: 0" : "+COPS: 0,0,\"Test Net\",3"); line("OK"); }
    else if (c == "AT+COPS=0" && set_["typed"] == "yes") { deregistered = false; line("OK"); }
    else if (c == "AT+CFUN=1" && set_["typed"] == "yes") { if (is("neveron")) line("+CME ERROR: 4"); else { cfun = 1; line("OK"); } }
    else if (c == "AT+CFUN=4") { if (is("stuck")) line("ERROR"); else { cfun = 4; line("OK"); } }
    else if (c == "AT+CFUN=0") { if (is("off0") || is("stuck")) line("ERROR"); else { cfun = 0; line("OK"); } }
    else if (c == "AT+CGDCONT?") { line("+CGDCONT: 1,\"IP\",\"" + stored + "\",\"0.0.0.0\",0,0"); line("OK"); }
    else if (c.rfind("AT+CGDCONT=1,\"IP\",\"", 0) == 0) { size_t q = c.find('"', 19); stored = c.substr(19, q - 19); if (c.substr(q) != "\",,0,0") fail("CGDCONT %s", c.c_str()); line("OK"); }
    else if (c == "ATD*99***1#") {
        if (stored != "test.apn-1") fail("dialled with APN %s", stored.c_str());
        dials++;
        if (is("refuse")) line("NO CARRIER");
        else { ppp_reset(); online = true; if (!is("mute")) { answerAt = clockNs + 1200000000ULL; later = "CONNECT"; } }
    }
    else if (c == "AT+CGACT=0,1") { hangups++; online = false; line("OK"); }
    else fail("the modem got \"%s\"", c.c_str());
}

// ---- the network's end of the PPP, written separately from the phone's ----
typedef std::string S;
static bool lcpOurs, lcpTheirs, ipOurs, ipTheirs, authed; static uint32_t accmTx; static uint64_t reqAt; static uint8_t pid_ = 40; static int lcpRejected, dnsAsks, noise, drops, badFrames;
static std::vector<S> gotIp; static S challenge = "0123456789abcdef";
static S auth() { return is("chap") ? S("\x03\x05\xc2\x23\x05", 5) : is("pap") || is("badlogin") ? S("\x03\x04\xc0\x23", 4) : is("mschap") ? S("\x03\x05\xc2\x23\x81", 5) : S(); }
static bool nakedToPap;
static uint16_t crc(const S &s) { uint16_t f = 0xffff; for (uint8_t b : s) { f ^= b; for (int i = 0; i < 8; i++) f = f & 1 ? f >> 1 ^ 0x8408 : f >> 1; } return f; }
static void ppp_out(unsigned proto, const S &d)
{
    S f = "\xff\x03"; if (proto == 0x21 && is("short")) f = "\x21"; else { f += (char)(proto >> 8); f += (char)proto; }
    f += d; uint16_t c = ~crc(f); f += (char)c; f += (char)(c >> 8);
    S w = "~"; for (uint8_t b : f) { if (b == 0x7e || b == 0x7d || (b < 32 && (proto == 0xc021 || accmTx >> b & 1))) { w += '}'; b ^= 32; } w += (char)b; }
    w += '~';
    if (is("noise") && ++noise % 3 == 0) w[w.size() / 2] ^= 1;
    data.tx += w;
}
static void cp(unsigned proto, int code, uint8_t id, const S &body) { S d; d += (char)code; d += (char)id; d += (char)((body.size() + 4) >> 8); d += (char)(body.size() + 4); ppp_out(proto, d + body); }
static void ask()
{
    reqAt = clockNs;
    if (!(lcpOurs && lcpTheirs)) { if (!lcpOurs) cp(0xc021, 1, ++pid_, S("\x02\x06\0\0\0\0\x05\x06\x11\x22\x33\x44\x07\x02\x08\x02", 16).substr(0, lcpRejected ? 12 : 16) + (nakedToPap ? S("\x03\x04\xc0\x23", 4) : auth())); }
    else if (!authed) { if (is("chap")) cp(0xc223, 1, 77, S(1, 16) + challenge + "net"); }
    else if (!ipOurs) cp(0x8021, 1, ++pid_, S("\x03\x06\x0a\x40\x40\x40", 6) + (is("vj") ? S("\x02\x06\x00\x2d\x0f\x01", 6) : S()));
}
static void ppp_reset() { lcpOurs = lcpTheirs = ipOurs = ipTheirs = false; authed = auth().empty(); accmTx = ~0U; data.rx.clear(); data.tx.clear(); nakedToPap = false; lcpRejected = 0; reqAt = 0; }
static void ppp_in(const S &f)
{
    if (f.size() < 6 || crc(f) != 0xf0b8) { badFrames++; return; }
    if ((uint8_t)f[0] != 0xff || f[1] != 3) fail("header of a frame");
    unsigned proto = (uint8_t)f[2] << 8 | (uint8_t)f[3]; S d = f.substr(4, f.size() - 6);
    if (proto == 0x21) { if (!ipOurs || !ipTheirs) fail("IP too early"); gotIp.push_back(d); return; }
    int code = (uint8_t)d[0]; uint8_t id = d[1]; size_t n = (uint8_t)d[2] << 8 | (uint8_t)d[3]; if (n != d.size()) fail("length of a control packet"); S o = d.substr(4);
    if (is("noise") && ++drops % 4 == 0) return;
    if (proto == 0xc021) {
        if (code == 1) { S rej; for (size_t i = 0; i < o.size(); i += (uint8_t)o[i + 1]) { if (o[i] != 2 && o[i] != 5) fail("LCP option %d", o[i]); if (is("nooptions")) rej += o.substr(i, (uint8_t)o[i + 1]); }
            if (rej.size()) { cp(0xc021, 4, id, rej); return; } cp(0xc021, 2, id, o); lcpTheirs = true; if (lcpOurs || !reqAt || is("impatient")) ask(); }
        else if (code == 2) { if (id == pid_) { lcpOurs = true; accmTx = 0; ask(); } }
        else if (code == 4) { if (o.find("\x07\x02") == S::npos) fail("rejected the wrong option"); lcpRejected++; ask(); }
        else if (code == 3) { if (o != S("\x03\x04\xc0\x23", 4)) fail("login NAK"); nakedToPap = true; ask(); }
        else if (code == 5) { cp(0xc021, 6, id, S()); online = false; }
        else if (code == 8) set_["protocol reject"] = "yes";
        else if (code == 10) set_["echo"] = "yes";
        return;
    }
    if (!lcpOurs || !lcpTheirs) return;
    if (proto == 0xc023) { S want = S("\x04") + "user" + S("\x06") + "secret"; authed = !is("badlogin") && o == want; cp(0xc023, authed ? 2 : 3, id, S(1, 0)); if (authed) ask(); return; }
    if (proto == 0xc223) { uint8_t h[16]; MD5_CTX c; MD5Init(&c); S t = S(1, (char)id) + "secret" + challenge; MD5Update(&c, t.data(), t.size()); MD5Final(h, &c); authed = o == S(1, 16) + S((char *)h, 16) + "user"; cp(0xc223, authed ? 3 : 4, id, S()); if (authed) ask(); return; }
    if (proto == 0x8021) {
        if (!authed) fail("IPCP before the login");
        if (code == 2) { if (id == pid_) ipOurs = true; return; }
        if (code == 4) { if (is("vj") && o == S("\x02\x06\x00\x2d\x0f\x01", 6)) { scene = "normal"; ask(); return; } fail("IPCP reject"); }
        if (code != 1) return;
        S nak, rej; dnsAsks++;
        for (size_t i = 0; i < o.size(); i += 6) {
            uint8_t t = o[i]; S have = o.substr(i + 2, 4), want = t == 3 ? S("\x0a\x01\x02\x03", 4) : t == 129 ? S("\x0a\x05\x05\x05", 4) : S("\x0a\x05\x05\x06", 4);
            if (is("nodns") && t != 3) { rej += o.substr(i, 6); continue; }
            if (is("latedns") && t != 3 && dnsAsks < 6) want = S("\x0a\x0b\x0c", 3) + (char)(t == 129 ? 13 : 14);
            if (is("noaddress") && t == 3) want = S(4, 0);
            if (have != want) nak += o.substr(i, 2) + want;
        }
        if (rej.size()) cp(0x8021, 4, id, rej); else if (nak.size()) cp(0x8021, 3, id, nak); else { cp(0x8021, 2, id, o); ipTheirs = true; if (!ipOurs && is("impatient")) ask(); }
        return;
    }
    fail("protocol %x", proto);
}
static void peer()
{
    step(ds); step(data);
    if (answerAt && clockNs >= answerAt) { answerAt = 0; line(later); }
    for (size_t n; (n = ds.rx.find('\r')) != S::npos;) { S c = ds.rx.substr(0, n); ds.rx.erase(0, n + 1); if (waiting) { waiting = false; stops++; line("ERROR"); continue; } if (!is("dead") && !(is("starting") && clockNs - born < 11000000000ULL)) at(c); }
    for (auto &l : slowly) if (l.first && clockNs >= l.first) { l.first = 0; ds.tx += l.second; }
    if (!online || is("silent")) { data.rx.clear(); return; }
    static S frame; static bool esc;
    for (uint8_t b : data.rx) { if (b == '~') { if (frame.size()) ppp_in(frame); frame.clear(); esc = false; } else if (b == '}') esc = true; else { if (b < 32 && accmTx && !is("impatient")) fail("control character not escaped"); frame += (char)(esc ? b ^ 32 : b); esc = false; } }
    data.rx.clear();
    if (data.opened && !(ipOurs && ipTheirs) && clockNs - reqAt > 3000000000ULL) ask();
}

// ---- the iOS side ----
static std::vector<S> given; static std::vector<struct leo_cell_link> links; static S outText;
static void net_link(void *c, const struct leo_cell_link *l) { nothing_held(); if (c != &given) fail("cookie"); links.push_back(*l); }
static void net_input(void *c, const unsigned char *b, unsigned n) { nothing_held(); if (c != &given) fail("cookie"); given.push_back(S((const char *)b, n)); }
static void emit(const char *s) { outText += s; }
static void type(const char *s) { ios6leo_cell_command(s, emit); }
static struct leo_cell_state look() { struct leo_cell_state s; ios6leo_cell_state(&s); return s; }
static S packet(unsigned n, unsigned seed) { S s(n, 0); for (unsigned i = 0; i < n; i++) s[i] = (char)(seed * 31 + i * 7); s[0] = 0x45; s[2] = (char)(n >> 8); s[3] = (char)n; return s; }
typedef std::vector<std::pair<uint64_t, void (*)()>> Plan;
static Plan plan;
static void in(double seconds, void (*f)()) { plan.push_back({clockNs + (uint64_t)(seconds * 1e9), f}); }
static void script() { for (size_t i = 0; i < plan.size(); i++) if (plan[i].second && clockNs >= plan[i].first) { auto f = plan[i].second; plan[i].second = 0; f(); } }
static void run(double seconds) { stopAt = clockNs + (uint64_t)(seconds * 1e9); static bool first = true; static IOLock *l; (void)first; (void)l; try { started(0, 0); } catch (Stop &) {} for (auto k : locks) k->held = 0; atOwner = 0; }
static bool sent(const char *c) { for (auto &a : all) if (a == c) return true; return false; }
static int bad;
#define OK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); bad = 1; } } while (0)
static void secrets(const S &t) { for (const char *s : {"0123456789", "1A2B", "3C4D", "CLIP", "private", "secret", "10.1.2.3", "10.5.5", "test.apn"}) if (t.find(s) != S::npos) { printf("FAIL shows %s\n", s); bad = 1; } }

int main(int c, char **v)
{
    scene = c > 1 ? v[1] : "normal"; S name = scene;
    { MD5_CTX m; uint8_t h[16]; MD5Init(&m); MD5Update(&m, "message digest", 14); MD5Final(h, &m); OK(!memcmp(h, "\xf9\x6b\x69\x7d\x7c\xb7\x93\x8d\x52\x5a\x2f\x31\xaa\xf1\x61\xd0", 16)); }
    ram = (uint8_t *)calloc(1, SMEM_BYTES); item(13, 2048); uint32_t sm = item(85, 32); p(sm + 4, 0x8010029);
    channel(ds, 0, "DS", 0, 0x100, 1024);
    if (name != "nochannel") channel(data, 7, "DATA1", 7, name == "packets" ? 0x200 : 0x100, 8192);
    std::vector<uint8_t> before(ram, ram + SMEM_BYTES);
    if (name == "absent") mode = 0; if (name == "ask") mode = 1;
    modem_register(); cell_register();
    struct leo_cell_net net = {&given, net_link, net_input}; struct leo_cell_set s; memset(&s, 0, sizeof s); s.version = 1;
    if (name == "absent") {
        type(""); OK(outText.find("leo_cell=1") != S::npos); OK(!started && !cellLock && !cellPpp && !cellQueue); OK(!look().have && look().age == -1);
        s.key = LEO_CELL_ASK; s.value = 1; OK(ios6leo_cell_set(&s) == -1); OK(ios6leo_cell_attach(&net) == -1); uint8_t ip[20] = {0x45}; OK(ios6leo_cell_output(ip, 20) == -1);
        OK(!memcmp(ram, before.data(), SMEM_BYTES));
        puts(bad ? "FAILED" : "PASSED"); return bad;
    }
    // The page in Settings, the rule "off until the person says so", and `cell test`. "typed" = the person has just agreed; without it AT+CFUN=1 fails the test.
    auto order = [&](unsigned key, unsigned value) { s.key = key; s.value = value; return ios6leo_cell_set(&s); };
    unsigned ticket = 0, spent = 0; auto page = [&](unsigned key, unsigned value, int pid = 77) { s.key = key; s.value = value; return ios6leo_cell_page(&s, pid, &ticket); };
    auto tap = [&] { set_["typed"] = "yes"; if (page(LEO_CELL_RADIO_ASK, 1) || !ticket) return -1; spent = ticket; return page(LEO_CELL_RADIO, spent); };
    const unsigned ALLOF = LEO_CELL_CAN_ASK | LEO_CELL_CAN_DATA | LEO_CELL_CAN_RADIO;
    if (name == "boot" || name == "stuck") {      // the modem comes up with the radio on, or it was on at a crash; saved switches are on
        OK(!ios6leo_cell_attach(&net)); OK(look().have == ALLOF && !look().radio_allowed && look().age == -1);
        strcpy(s.apn, "test.apn-1"); OK(!order(LEO_CELL_APN, 0)); memset(s.apn, 0, sizeof s.apn); OK(!order(LEO_CELL_DATA, 1)); OK(!order(LEO_CELL_PLANE, 0)); OK(!order(LEO_CELL_ASK, 60));
        run(60); OK(cfun == (name == "stuck" ? 1 : 0)); if (name == "stuck") OK(look().verdict == LEO_CELL_V_OFF_FAILED);
        run(3000); OK(!dials && !sent("AT+CFUN=1") && !look().radio_allowed && look().link != LEO_CELL_LINK_UP); if (name == "boot") OK(!cfun && look().radio == LEO_CELL_RADIO_OFF);
        if (name == "stuck") { OK(!page(LEO_CELL_TEST, 1) && look().testing); run(60); OK(!look().testing && look().verdict == LEO_CELL_V_OFF_FAILED); }
        puts(bad ? "FAILED" : "PASSED"); return bad;
    }
    if (name == "page") {
        cfun = 0; OK(!ios6leo_cell_attach(&net)); cellWake = false; run(500); OK(!memcmp(ram, before.data(), SMEM_BYTES) && all.empty());
        for (unsigned key : {LEO_CELL_TEST, LEO_CELL_RADIO_ASK, LEO_CELL_RADIO}) for (unsigned v : {0U, 1U, 7U}) OK(order(key, v) == -1);                            // root: never
        for (unsigned v : {1U, 2U, 0xffffffffU}) OK(page(LEO_CELL_RADIO, v) == -1); OK(page(LEO_CELL_DATA, 1) == -1 && page(LEO_CELL_APN, 0) == -1 && page(LEO_CELL_PLANE, 1) == -1 && page(LEO_CELL_ASK, 1) == -1 && page(99, 1) == -1);
        OK(!page(LEO_CELL_RADIO_ASK, 1) && ticket); unsigned k = ticket; OK(!look().ticket); OK(page(LEO_CELL_RADIO, k, 78) == -1); OK(page(LEO_CELL_RADIO, k) == -1);     // another process burns it
        OK(!page(LEO_CELL_RADIO_ASK, 1)); k = ticket; run(61); OK(page(LEO_CELL_RADIO, k) == -1);                                                                      // too late
        OK(!page(LEO_CELL_RADIO_ASK, 1)); k = ticket; OK(!page(LEO_CELL_RADIO, 0)); OK(page(LEO_CELL_RADIO, k) == -1); run(5);                                          // off ends the question
        OK(!cfun && !look().radio_allowed && !sent("AT+CFUN=1"));
        OK(!page(LEO_CELL_TEST, 1) && look().testing && !page(LEO_CELL_TEST, 1)); run(20); OK(!look().testing && look().verdict == LEO_CELL_V_READY_OFF && !cfun);
        OK(!tap()); k = spent; OK(k != 0); OK(look().radio_allowed && look().testing); run(30); set_["typed"] = ""; OK(cfun == 1 && look().verdict == LEO_CELL_V_ALL && !look().testing && look().radio == LEO_CELL_RADIO_ON);
        OK(page(LEO_CELL_RADIO, k) == -1); size_t m = all.size(); (void)m; run(100); OK(!dials);                                                                       // data is its own switch
        OK(!order(LEO_CELL_PLANE, 1)); run(4); OK(!cfun && !look().radio_allowed); OK(page(LEO_CELL_RADIO_ASK, 1) == -1); outText.clear(); type(" radio on yes"); run(3); OK(outText.find("airplane mode") != S::npos && !cfun);
        OK(!order(LEO_CELL_PLANE, 0)); run(100); OK(!cfun && !look().radio_allowed);                                                                                     // the plane is gone, the radio stays off
        strcpy(s.apn, "test.apn-1"); OK(!order(LEO_CELL_APN, 0)); memset(s.apn, 0, sizeof s.apn); OK(!order(LEO_CELL_DATA, 1)); run(100); OK(!dials && !cfun);
        OK(!tap()); run(40); OK(look().link == LEO_CELL_LINK_UP && dials == 1); set_["typed"] = "";
        OK(!page(LEO_CELL_RADIO, 0)); run(3); OK(!cfun && look().link == LEO_CELL_LINK_DOWN && look().radio == LEO_CELL_RADIO_OFF && !look().carrier[0] && !look().bars); OK(!order(LEO_CELL_DATA, 1)); run(1000); OK(!cfun && dials == 1);
        OK(!tap()); in(0.05, [] { struct leo_cell_set q; memset(&q, 0, sizeof q); q.version = 1; q.key = LEO_CELL_RADIO; unsigned x; ios6leo_cell_page(&q, 77, &x); }); run(20); OK(!cfun && !look().radio_allowed && !look().testing);
        secrets(outText); secrets(console); puts(bad ? "FAILED" : "PASSED"); return bad;
    }
    if (name == "abort") {                        // off while the modem looks for networks, which can take a minute
        cfun = 0; OK(!tap()); run(6); OK(cfun == 1 && waiting); OK(!page(LEO_CELL_RADIO, 0)); run(3); OK(!cfun && stops == 1 && !look().radio_allowed); run(10); OK(!look().testing); puts(bad ? "FAILED" : "PASSED"); return bad;
    }
    std::map<S, int> verdict = {{"late", LEO_CELL_V_ALL}, {"starting", LEO_CELL_V_ALL}, {"busy", LEO_CELL_V_ALL}, {"searching", LEO_CELL_V_ALL}, {"nopower", LEO_CELL_V_NO_SIM_OFF}, {"locked", LEO_CELL_V_OPERATOR_LOCK},
        {"locked2", LEO_CELL_V_OPERATOR_LOCK}, {"denied", LEO_CELL_V_DENIED}, {"nowhere", LEO_CELL_V_NO_SIGNAL}, {"attach", LEO_CELL_V_CALLS}, {"picked", LEO_CELL_V_ALL}, {"silentmodem", LEO_CELL_V_NO_MODEM}, {"neveron", LEO_CELL_V_ON_FAILED}};
    if (verdict.count(name)) {
        if (name == "silentmodem") scene = "dead"; if (name == "nopower" || name == "neveron") cfun = 0;
        OK(!ios6leo_cell_attach(&net)); strcpy(s.apn, "test.apn-1"); OK(!order(LEO_CELL_APN, 0)); memset(s.apn, 0, sizeof s.apn);
        cellWake = false; run(500); OK(!memcmp(ram, before.data(), SMEM_BYTES) && all.empty());
        born = clockNs; if (name == "nopower" || name == "silentmodem") type(" test"); else OK(!tap()); run(130); set_["typed"] = ""; printf("%s\n", outText.c_str());
        OK(look().verdict == (unsigned)verdict[name] && !look().testing); OK(name == "neveron" ? !look().radio_allowed : true); if (name == "nopower" || name == "silentmodem") OK(!sent("AT+CFUN=1"));
        size_t n = all.size(); run(500); OK(all.size() == n && !dials); secrets(outText); secrets(console);
        if (name == "nopower") { OK(!tap()); run(30); OK(cfun == 1 && look().verdict == LEO_CELL_V_ALL); }
        if (name == "attach") { type(" data on"); run(40); OK(attached && look().link == LEO_CELL_LINK_UP); OK(!order(LEO_CELL_DATA, 0)); run(20); OK(look().link == LEO_CELL_LINK_UP); type(" data off"); run(20); OK(look().link == LEO_CELL_LINK_DOWN); }
        if (name == "denied") { type(" data on"); run(40); OK(!dials && !sent("AT+CGATT=1")); }
        if (name == "picked") OK(sentAuto);
        puts(bad ? "FAILED" : "PASSED"); return bad;
    }
    if (mode) cellNow.radio_allowed = 1;          // the older scenes begin after the person has switched the radio on
    // Nobody asks: nothing happens, not even a wake-up.
    in(3000, [] { type(""); });
    cellWake = false; run(2999); OK(!memcmp(ram, before.data(), SMEM_BYTES)); OK(wakes == 1 && idle && all.empty());
    run(40);
    if (name == "dead") { OK(outText.find("does not answer") != S::npos); OK(look().asked == LEO_CELL_ASK_FAILED && look().age == -1); puts(bad ? "FAILED" : "PASSED"); return bad; }
    auto st = look();
    OK(st.asked == LEO_CELL_ASK_DONE && st.age >= 0 && st.radio == LEO_CELL_RADIO_ON); if (name == "normal") printf("%s\n", outText.c_str());
    OK(st.sim == (name == "nosim" ? LEO_CELL_SIM_NONE : name == "pin" ? LEO_CELL_SIM_NEEDS_PIN : LEO_CELL_SIM_READY));
    OK(st.signal == -79 && st.bars == 5 && !strcmp(st.carrier, "Test Net") && st.access == LEO_CELL_ACCESS_EDGE && st.voice == LEO_CELL_REG_HOME);
    if (name == "ask") {
        OK(st.have == LEO_CELL_CAN_ASK); s.key = LEO_CELL_DATA; s.value = 1; OK(ios6leo_cell_set(&s) == -1); s.key = LEO_CELL_PLANE; OK(ios6leo_cell_set(&s) == -1); OK(ios6leo_cell_attach(&net) == -1);
        outText.clear(); for (const char *q : {"data on", "radio on", "radio on yes", "radio off"}) type(q); OK(outText.find("cell: ok") == S::npos && outText.find("goes on") == S::npos);
        s.key = LEO_CELL_ASK; s.value = 9; OK(ios6leo_cell_set(&s) == -1); s.value = 30; OK(!ios6leo_cell_set(&s)); size_t n = all.size(); run(95); OK(all.size() >= n + 3 * 8 && all.size() <= n + 5 * 8);
        for (auto &a : all) OK(a.find('=') == S::npos || a == "AT+CMEE=1");
        // the `modem` command and `cell` take turns
        atOwner = 1; outText.clear(); auto keep = started; ios6leo_modem_command("", emit); try { stopAt = ~0ULL; started(0, 0); } catch (Stop &) {} started = keep; OK(outText.find("using the AT channel") != S::npos && !modemBusy); atOwner = 0;
        secrets(outText); secrets(console); puts(bad ? "FAILED" : "PASSED"); return bad;
    }
    // what must be refused
    s.key = 99; OK(ios6leo_cell_set(&s) == -1); s.key = LEO_CELL_APN; strcpy(s.apn, "a\",\"x"); OK(ios6leo_cell_set(&s) == -1); memset(s.apn, 'a', sizeof s.apn); OK(ios6leo_cell_set(&s) == -1); memset(s.apn, 0, sizeof s.apn);
    uint8_t ip[20] = {0x45}; OK(ios6leo_cell_output(ip, 20) == -1);
    if (name == "radio" || name == "off0") {
        type(" radio off"); run(8); OK(cfun == (name == "off0" ? 4 : 0)); OK(look().radio == LEO_CELL_RADIO_OFF && !look().bars); deregistered = true;
        type(" apn test.apn-1"); type(" data on"); run(300); OK(!dials && cfun != 1); OK(look().link == LEO_CELL_LINK_WAITING && look().link_error == LEO_CELL_E_RADIO_OFF);
        s.key = LEO_CELL_PLANE; s.value = 0; OK(!ios6leo_cell_set(&s)); run(100); OK(cfun != 1);
        outText.clear(); type(" radio on"); run(10); OK(cfun != 1); OK(outText.find("agree each time") != S::npos);
        set_["typed"] = "yes"; type(" radio on yes"); run(30); OK(cfun == 1 && sent("AT+COPS=0")); run(400); OK(look().link == LEO_CELL_LINK_UP);
        s.value = 1; OK(!ios6leo_cell_set(&s)); run(20); OK(cfun != 1 && look().link == LEO_CELL_LINK_DOWN && !look().data_wanted); size_t n = all.size(); run(1000); OK(all.size() == n);
        puts(bad ? "FAILED" : "PASSED"); return bad;
    }
    OK(!ios6leo_cell_attach(&net) && ios6leo_cell_attach(&net) == -1);
    type(" data on"); run(4); OK(look().link_error == LEO_CELL_E_NO_APN || name == "pin" || name == "nosim"); OK(!dials);
    outText.clear(); type(" apn test.apn-1 user secret"); OK(look().apn_set);
    double wait = name == "mute" ? 75 : name == "noise" ? 200 : 30; run(wait); st = look(); type(""); run(3); secrets(outText); secrets(console);
    std::map<S, int> no = {{"pin", LEO_CELL_E_SIM}, {"nosim", LEO_CELL_E_SIM}, {"roaming", LEO_CELL_E_ROAMING}, {"refuse", LEO_CELL_E_DIAL}, {"nochannel", LEO_CELL_E_DIAL}, {"badlogin", LEO_CELL_E_LOGIN}};
    if (name == "silent" || name == "noaddress") { run(120); st = look(); OK(st.link_error == (unsigned)(name == "silent" ? LEO_CELL_E_PPP : LEO_CELL_E_NO_ADDRESS)); no[name] = st.link_error; }
    if (no.count(name)) {
        OK(st.link == LEO_CELL_LINK_WAITING && st.link_error == (unsigned)no[name]); OK(links.empty());
        if (name == "pin" || name == "nosim" || name == "roaming") OK(!dials);
        int d = dials; run(3600); OK(dials - d <= 16); OK(cfun == 1 && !set_.count("typed"));
        if (name == "roaming") { type(" roaming on"); run(20); OK(look().link == LEO_CELL_LINK_UP); type(" roaming off"); run(20); OK(look().link != LEO_CELL_LINK_UP); }
        type(" data off"); run(10); OK(look().link == LEO_CELL_LINK_DOWN && look().link_error == LEO_CELL_E_NONE); puts(bad ? "FAILED" : "PASSED"); return bad;
    }
    OK(st.link == LEO_CELL_LINK_UP); if (st.link != LEO_CELL_LINK_UP) { printf("link %u error %u ppp %u\n%s", st.link, st.link_error, cellPpp->phase, console.c_str()); return 1; }
    OK(!memcmp(st.ip, "\x0a\x01\x02\x03", 4) && !memcmp(st.peer, "\x0a\x40\x40\x40", 4)); OK(st.mtu == 1500); OK(links.size() == 1 && links[0].up && !memcmp(links[0].ip, st.ip, 4) && links[0].mtu == 1500);
    OK(!memcmp(st.dns[0], name == "nodns" ? "\0\0\0\0" : "\x0a\x05\x05\x05", 4) && !memcmp(st.dns[1], name == "nodns" ? "\0\0\0\0" : "\x0a\x05\x05\x06", 4));
    OK(!cellPpp->password[0]); if (name != "noise") OK(dials == 1);
    if (name == "noise") { puts(bad ? "FAILED" : "PASSED"); return bad; }
    // packets both ways, every length class and every byte value
    std::vector<S> out; slowReader = name == "slow"; unsigned full = 0;
    for (unsigned i = 0; i < 400; i++) { S k = packet(20 + i * 37 % 1481, i); int r = ios6leo_cell_output((const unsigned char *)k.data(), k.size()); if (r == 1) full++; else { OK(!r); out.push_back(k); } if (i % 20 == 19) run(slowReader ? 0.02 : 0.05); }
    run(slowReader ? 60 : 2); OK(gotIp == out); OK(slowReader ? full > 0 : full == 0);
    S big(1501, 0x45); OK(ios6leo_cell_output((const unsigned char *)big.data(), 1501) == -1); big[0] = 0x60; OK(ios6leo_cell_output((const unsigned char *)big.data(), 100) == -1); OK(ios6leo_cell_output((const unsigned char *)big.data(), 19) == -1);
    slowReader = false; out.clear(); for (unsigned i = 0; i < 400; i++) { S k = packet(20 + i * 53 % 1481, i); out.push_back(k); ppp_out(0x21, i % 5 ? k : k + S(3, 0)); if (i % 10 == 9) run(0.05); } run(1); OK(given == out);
    given.clear(); S six = packet(60, 1); six[0] = 0x60; ppp_out(0x21, six); S lie = packet(60, 1); lie[3] = 90; ppp_out(0x21, lie); ppp_out(0x21, S("\x45")); ppp_out(0x57, six); data.tx += S(5000, 'x') + "~"; run(1); OK(given.empty() && set_["protocol reject"] == "yes" && cellPpp->bad >= 2);
    cp(0xc021, 9, 5, S("\1\2\3\4hello", 9)); run(1); OK(set_["echo"] == "yes"); OK(look().link == LEO_CELL_LINK_UP);
    // quiet: few wake-ups
    run(10); unsigned long w = wakes; run(20); OK(wakes - w < 700);
    // the connection breaks, three ways, and comes back
    unsigned count = look().link_count;
    online = false; line("NO CARRIER"); run(1.5); OK(!links.back().up && look().link == LEO_CELL_LINK_WAITING && look().link_error == LEO_CELL_E_LOST && !look().ip[0]); run(30); OK(look().link == LEO_CELL_LINK_UP && links.back().up && look().link_count == count + 1);
    cp(0xc021, 5, 9, S()); run(30); OK(look().link == LEO_CELL_LINK_UP && look().link_count == count + 2);
    p(data.ours, 0); run(0.5); OK(!links.back().up); p(data.ours, 1); run(30); OK(look().link == LEO_CELL_LINK_UP && look().link_count == count + 3);
    // roaming begins while connected
    scene = "roaming"; run(130); OK(look().link != LEO_CELL_LINK_UP && look().link_error == LEO_CELL_E_ROAMING); scene = name; run(400); OK(look().link == LEO_CELL_LINK_UP);
    // a second sender, orders in the middle of a step
    count = look().link_count; in(0.5, [] { type(" data off"); }); run(12); OK(look().link == LEO_CELL_LINK_DOWN && !links.back().up && hangups && !online); size_t n = all.size(); run(500); OK(all.size() == n && dials > 0);
    in(0.2, [] { type(" data on"); }); in(0.7, [] { type(" data off"); }); run(20); OK(look().link == LEO_CELL_LINK_DOWN); type(" data on"); run(20); OK(look().link == LEO_CELL_LINK_UP);
    p(sm + 4, 0x8010069); p(data.ours, 0); p(ds.ours, 0); run(60); OK(look().link == LEO_CELL_LINK_WAITING && look().link_error == LEO_CELL_E_NO_MODEM);
    for (auto &a : all) for (const char *q : {"CFUN=1", "COPS=", "CMGS", "CGSN", "CIMI", "CPIN=", "CLCK", "CPWD", "$", "@", "CCID"}) if (a.find(q) != S::npos) { printf("FAIL forbidden %s\n", a.c_str()); bad = 1; }
    for (auto &a : all) if (a[2] == 'D' && a != "ATD*99***1#") { puts("FAIL dialled a number"); bad = 1; }
    secrets(outText); secrets(console);
    puts(bad ? "FAILED" : "PASSED"); return bad;
}
