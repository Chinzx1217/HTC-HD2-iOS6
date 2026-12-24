// PC test of the real IOS6LeoKeyLight.h: virtual clock, timer that looks for work 1024 times a second.
// It proves the decisions and the switching pattern, not the lamp, its real brightness or what the eye sees.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
typedef uint32_t boolean_t, UInt32; typedef uint64_t AbsoluteTime; typedef void *thread_call_param_t; typedef void (*Func)(void *, void *);
#define FALSE 0
#define bzero(p, n) memset(p, 0, n)
enum { kIODirectionInOut, kIOMapInhibitCache, kMicrosecondScale = 1000 };
static uint64_t T = 5000000000ULL; static int masked, lockDepth, bootArg = -1; static uint32_t regs[1024];
static boolean_t ml_set_interrupts_enabled(boolean_t on) { int old = !masked; masked = !on; return old; }
struct IOLock { }; static IOLock *IOLockAlloc() { return new IOLock; }
static void IOLockLock(IOLock *) { CHECK(!lockDepth++); } static void IOLockUnlock(IOLock *) { CHECK(!--lockDepth); }
struct Call { Func f; uint64_t at; }; typedef Call *thread_call_t; static Call *call; static uint64_t calls;
static Call *thread_call_allocate(Func f, void *) { return call = new Call{f, 0}; }
static void thread_call_enter(Call *c) { c->at = 1; } static void thread_call_enter_delayed(Call *c, uint64_t at) { c->at = at; }
static void clock_interval_to_deadline(uint32_t n, uint32_t scale, uint64_t *d) { *d = T + (uint64_t)n * scale; }
static uint32_t OSBitOrAtomic(uint32_t v, volatile UInt32 *p) { uint32_t o = *p; *p = o | v; return o; }
static uint32_t OSBitAndAtomic(uint32_t v, volatile UInt32 *p) { uint32_t o = *p; *p = o & v; return o; }
static void OSMemoryBarrier() {} static void IOSleep(int) {}
#define IOLog(...) (void)0
struct IOMemoryMap { void *getAddress() { return regs; } };
struct IOMemoryDescriptor { static IOMemoryDescriptor *withPhysicalAddress(uint32_t a, int, int) { CHECK(a == 0xa9000000U); return new IOMemoryDescriptor; } IOMemoryMap *map(int) { return new IOMemoryMap; } };
static bool PE_parse_boot_argn(const char *n, void *v, int) { CHECK(!strcmp(n, "leo_keylight")); if (bootArg < 0) return false; memcpy(v, &bootArg, 4); return true; }
static uint64_t nowNs() { return T; } static int ledBoot = 2, ledPolicy = 2;
#define __asm__
#define __volatile__(...) (void)0
#include "IOS6LeoKeyLight.h"
#undef __asm__
#undef __volatile__

static bool pin() { return regs[0x804 / 4] >> 5 & 1; }
static double jitterMs;                                         // work that starts late
static double run(double ms) {                                  // part of the time the pin was high
    uint64_t end = T + (uint64_t)(ms * 1e6), high = 0; static uint64_t tick = 0;
    while (T < end) {
        if (call->at == 1) { call->at = 0; ++calls; call->f(0, 0); CHECK(!masked && !lockDepth); continue; }
        uint64_t next = (T * 1024 / 1000000000 + 1) * 1000000000 / 1024; (void)tick;
        while (next <= T) next += 976562;
        if (jitterMs > 0) next += (uint64_t)(jitterMs * 1e6 * (rand() % 100) / 100);
        if (next > end) next = end;
        if (pin()) high += next - T;
        T = next;
        if (call->at && call->at <= T) { call->at = 0; ++calls; call->f(0, 0); CHECK(!masked && !lockDepth); }
        CHECK((regs[0x804 / 4] | 32) == 0xffffffffU && (regs[0x824 / 4] | 32) == (0x5a5a5a5aU | 32));   // nobody else's bits
    }
    return high / (ms * 1e6);
}
static void set(unsigned k, unsigned v) { CHECK(!ios6leo_keys_set(k, v)); }
static void screen(bool on) { ios6leo_keylight_screen(on); }

int main() {
    regs[0x804 / 4] = 0xffffffffU; regs[0x824 / 4] = 0x5a5a5a5aU; char text[560]; leo_keys_state s;
    // switched off by the boot argument: no register changes, no thread call
    bootArg = 0; ios6leo_keylight_start(); screen(true); ios6leo_keylight_key(); ios6leo_keylight_notice();
    CHECK(!call && regs[0x804 / 4] == 0xffffffffU && regs[0x824 / 4] == 0x5a5a5a5aU && ios6leo_keys_set(1, 1) == -1);
    ios6leo_keys_state(&s); CHECK(s.have == 0 && s.defaults[2] == 10 && s.version == 1); ios6leo_keylight_command("on", text, 560); CHECK(strstr(text, "leo_keylight=0"));
    puts("leo_keylight=0: pin and timer never touched OK");
    bootArg = -1; ios6leo_keylight_start(); CHECK(klReady && !pin() && (regs[0x824 / 4] & 32) && klFoundOut == 1 && klFoundOe == (0x5a5a5a5aU >> 5 & 1)); run(1000); CHECK(!pin() && !calls);

    // default: 10 s from the screen, again with a key, nothing with the screen off
    screen(true); CHECK(run(50) > .95); uint64_t c = calls; CHECK(run(9900) == 1 && calls == c); run(100); CHECK(!pin()); CHECK(run(60000) == 0 && calls <= c + 1);
    ios6leo_keylight_key(); CHECK(run(5000) > .999); ios6leo_keylight_key(); CHECK(run(9900) == 1); run(200); CHECK(!pin());
    ios6leo_keylight_key(); run(1000); CHECK(pin()); screen(false); run(2); CHECK(!pin()); run(20000); c = calls; ios6leo_keylight_key(); CHECK(run(600000) == 0 && calls == c && !call->at);
    puts("default: on at once, 10 s, key starts it again, dark with the screen, no timer in standby OK");
    ios6leo_keylight_notice(); CHECK(run(60000) == 0 && calls == c); puts("missed notification without its switch: nothing OK");
    set(2, 255); screen(true); run(10); c = calls; CHECK(run(3600000) == 1 && calls == c); set(2, 5); CHECK(run(4900) > .99); run(200); CHECK(!pin()); puts("with the screen: on for an hour, no timer; 5 s OK");

    // ranges
    CHECK(ios6leo_keys_set(0, 1) && ios6leo_keys_set(1, 2) && ios6leo_keys_set(2, 4) && ios6leo_keys_set(2, 61) && ios6leo_keys_set(2, 254) && ios6leo_keys_set(3, 5) && ios6leo_keys_set(4, 2001) && ios6leo_keys_set(5, ~0u) && ios6leo_keys_set(6, 999) && ios6leo_keys_set(6, 8001) && ios6leo_keys_set(7, 2) && ios6leo_keys_set(8, 0) && ios6leo_keys_set(9, 0) && ios6leo_keys_set(10, 1));
    ios6leo_keys_state(&s); CHECK(s.have == 0x3fe && s.light == 1 && s.timeout == 5 && !s.anim && s.breath == 3000); ledPolicy = 0; ios6leo_keys_state(&s); CHECK(s.have == 0x103fe); ledBoot = 0; ios6leo_keys_state(&s); CHECK(s.have == 0x37e); ledBoot = ledPolicy = 2;
    puts("ranges and have bits OK");

    // fade
    set(3, 1); set(4, 2000); set(5, 1000); screen(false); run(100); screen(true); double last = -1; printf("fade in 2 s, light per 200 ms:"); c = calls;
    for (int i = 0; i < 10; i++) { double d = run(200); printf(" %.0f%%", d * 100); CHECK(d >= last - .02); last = d; } printf("; %u calls\n", (unsigned)(calls - c)); CHECK(last > .85); run(100); c = calls; CHECK(run(2800) == 1 && calls == c);
    printf("fade out 1 s:"); last = 2; for (int i = 0; i < 6; i++) { double d = run(200); printf(" %.0f%%", d * 100); CHECK(d <= last + .02); last = d; } puts(""); CHECK(!pin()); c = calls; run(5000); CHECK(calls == c && !pin());
    ios6leo_keylight_key(); run(600); screen(false); run(12); CHECK(!pin() && run(5000) == 0); set(4, 0); screen(true); CHECK(run(100) > .97); set(5, 0); run(4800); run(300); CHECK(!pin()); puts("fade: 0 ms = at once, screen off = dark at once OK");

    // breathing, late timer too
    set(4, 300); set(5, 600); set(3, 2); set(6, 1000); set(2, 60); run(100); c = calls; double b = run(20000); printf("breathing: %.0f%% on average, %.0f calls a second\n", b * 100, (calls - c) / 20.); CHECK(b > .2 && b < .5);
    jitterMs = 3; double j = run(20000); printf("the same with work up to 3 ms late: %.0f%%\n", j * 100); jitterMs = 0; CHECK(j > .15 && j < .7);
    // blink and flash
    set(3, 3); screen(false); run(50); screen(true); run(2); int edges = 0; bool was = pin(); CHECK(was); for (int i = 0; i < 1000; i++) { run(1); if (pin() != was) { was = pin(); ++edges; } } CHECK(edges == 4 && pin());
    set(3, 4); run(1000); CHECK(pin()); c = calls; ios6leo_keylight_key(); double f = run(200); printf("flash: dark %.0f ms of 200, %u calls\n", (1 - f) * 200, (unsigned)(calls - c)); CHECK(f > .4 && f < .6 && pin()); puts("double blink and flash OK");

    // preview of each, back to what was
    for (unsigned a = 0; a < 5; a++) for (int lit = 0; lit < 2; lit++) {
        set(3, a); set(2, 5); if (lit) set(2, 255); else run(9000);
        run(1000); if (a != 2) CHECK(pin() == !!lit); set(8, 1); ios6leo_keys_state(&s); CHECK(s.previewing); double d = run(200); CHECK(d < .05); d = run(1500); CHECK(d > .15); run(7000); ios6leo_keys_state(&s); CHECK(!s.previewing); if (a != 2) CHECK(pin() == !!lit);
        if (a == 2 && !lit) CHECK(run(3000) == 0);
        c = calls; run(3000); if (a != 2) CHECK(calls == c); }
    set(8, 1); run(500); screen(false); run(10); CHECK(!pin()); ios6leo_keys_state(&s); CHECK(!s.previewing && ios6leo_keys_set(8, 1)); puts("preview: plays, ends, light as before; refused in the dark OK");

    // missed notification
    run(1000); set(7, 1); set(6, 3000); c = calls; ios6leo_keylight_notice(); double on = 0; for (int i = 0; i < 300; i++) on += run(1000); printf("missed: %u timer calls, light %.0f s in all, over after:", (unsigned)(calls - c), on); CHECK(!klBreaths && !call->at && !pin()); puts(" 5 minutes at most OK"); c = calls; CHECK(run(3600000) == 0 && calls == c);
    ios6leo_keylight_notice(); run(16500); CHECK(klBreaths == 19); screen(true); run(10); CHECK(!klBreaths); screen(false); run(10); CHECK(run(30000) == 0); ios6leo_keylight_notice(); run(500); set(7, 0); run(12); CHECK(run(30000) == 0);
    set(7, 1); ios6leo_keylight_notice(); run(500); set(1, 0); run(12); CHECK(run(30000) == 0); screen(true); ios6leo_keylight_key(); CHECK(run(20000) == 0 && ios6leo_keys_set(8, 1)); puts("missed: ends with the screen or its switch; light off = always dark OK");
    ios6leo_keylight_command("default", text, 560); CHECK(strstr(text, "keylight on time=10 s anim=none")); ios6leo_keylight_command("time 7", text, 560); CHECK(klValue[2] == 7); ios6leo_keylight_command("screen", text, 560); CHECK(klValue[2] == 255); ios6leo_keylight_command("in", text, 560); CHECK(!strncmp(text, "refused", 7)); ios6leo_keylight_command("breath 2000", text, 560); CHECK(klValue[6] == 2000); ios6leo_keylight_command("", text, 560); printf("%s", text); CHECK(strlen(text) < 540);

    // anything in any order: never lit in the dark (missed off), never stuck, always ends quiet
    srand(1); set(9, 1); for (int i = 0; i < 60000; i++) { switch (rand() % 9) { case 0: screen(true); break; case 1: screen(false); break; case 2: case 3: ios6leo_keylight_key(); break; case 4: ios6leo_keylight_notice(); break; case 5: ios6leo_keys_set(8, 1); break;
        default: { unsigned k = 1 + rand() % 6; ios6leo_keys_set(k, k == 2 ? (rand() % 4 ? 5 + rand() % 9 : 255) : k == 3 || k == 1 ? rand() % 5 : rand() % 2500); } }
        jitterMs = rand() % 3; run(rand() % 4 ? rand() % 40 : rand() % 3000); if (!klScreen) { run(12); CHECK(!pin()); } }
    jitterMs = 0; screen(false); run(100); CHECK(!pin() && !call->at); puts("60000 random steps OK\nALL TESTS OK");
}
