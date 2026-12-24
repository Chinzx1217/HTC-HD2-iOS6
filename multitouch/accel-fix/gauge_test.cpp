// PC test: the real leo_touch_transport.c and IOS6LeoAccel.h together on the emulator's I2C controller (same rules as
// qemu\src\hw\arm\htcleo\msm_i2c.c: no RX state bits, bytes at once). The battery chip fails again and again, touch
// reports and accelerometer reads go on between. mock.h = first part of accel\tools\host_test.cpp (cut out by check2.py).
//   argument "silent" = 0x26 gives no address answer; "mute" = answers, but the 1-byte read never shows its state (0x302)
#include "mock.h"
#include "transport.inc"
static unsigned clears; static bool silent, clearWorks;
static struct Msm { bool active, reading, error, full, lastPending, final; uint8_t addr, cmd, data; unsigned n;
 uint8_t next() { ++n; if (addr == 0x15) return n == 1 ? 0x5a : n == 9 ? 1 : 0; if (addr == 0x66) return cmd == 0x79 ? (n == 1 ? 0x40 : 0) : 0; return 0x40; }
 void stop() { active = reading = lastPending = final = false; } void fetch() { data = next(); full = true; }
 void write(uint32_t v) { if (v & 0x100) { error = full = lastPending = final = false; n = 0; addr = (v >> 1) & 127; if (addr == 0x26 && silent) { active = false; error = true; } else { active = true; reading = v & 1; if (reading) fetch(); else if (v & 0x200) stop(); } }
  else if (active && !reading) { if (!n++) cmd = v; if (v & 0x200) stop(); } else if (active && (v & 0x200)) lastPending = true; }
 uint32_t read() { uint8_t v = data; if (!full) return 0; full = false; if (active && reading) { if (final) stop(); else { if (lastPending) { final = true; lastPending = false; } fetch(); } } return v; }
 uint32_t status() { uint32_t s = (full ? 2 : 0) | (active ? 0x300 : 0) | (error ? 0xc8 : 0); error = false; return s; } } msm;
static bool touchWaits;
static uint32_t rdr(void *, uint32_t region, uint32_t off) { T += 500; if (region == 2) return off == 0x858 && !touchWaits ? 1U << 24 : 0; if (region) return 0; return off == 8 ? msm.status() : off == 12 ? msm.read() : off == 16 ? 0x300 : 0; }
static void wrr(void *, uint32_t region, uint32_t off, uint32_t v) { T += 500; if (!region && !off) msm.write(v); }
static uint64_t now(void *) { return T; }
static int wait(void *, uint32_t us) { T += us * 1000ULL; return 1; }
static int clear(void *) { ++clears; return -3; }                          // what the emulator boot showed: never succeeds
#include "IOS6LeoAccel.h"
static void run(double ms) { uint64_t end = T + (uint64_t)(ms * 1e6); for (;;) { IOTimerEventSource *n = 0; for (IOTimerEventSource *t : IOTimerEventSource::all) if (t->at && (!n || t->at < n->at)) n = t; if (!n || n->at > end) break; if (n->at > T) T = n->at; n->at = 0; n->f(n->o, n); } if (T < end) T = end; }
int main(int argc, char **argv) {
 silent = argc > 1 && !strcmp(argv[1], "silent"); IOService platform; char text[512]; leoAuxBusOwner = new IOHIDEventService; leoAuxBusOwner->init(); leoAuxBusOwner->lock = IOLockAlloc();
 LeoTouchState *s = &leoAuxBusOwner->state; s->ready = 1; s->io.read = rdr; s->io.write = wrr; s->io.now_ns = now; s->io.delay_us = wait; s->io.poll_bound = 4096; s->io.recover_bus = clear;
 args["leo_accel"] = 1; ios6leo_register_accel(&platform); accelService->opened = true; OSDictionary *d = new OSDictionary; d->m["ReportInterval"] = OSNumber::withNumber(33334, 32); accelService->setProperties(d);
 unsigned gauge = 0, touch = 0, light = 0; LeoTouchReport rep; uint8_t b[10], on = 0x40;
 for (int i = 0; i < 300; i++) { size_t a = packets.size();
  uint8_t status = 0; int r = leo_touch_aux_read(s, 0x26, 1, &status, 1); gauge += r != 0; CHECK(s->ready); if (!r) r = leo_touch_aux_read(s, 0x26, 8, b, 10);
  for (int k = 0; k < 5; k++) { run(20); touchWaits = true; r = leo_touch_transport_poll(s, &rep); touchWaits = false; if (r != 1) { printf("round %d: touch poll %d\n", i, r); return 1; } ++touch; }
  CHECK(leo_touch_aux_write(s, 0x66, 0x22, &on, 1) == 0); ++light;
  run(400); if (packets.size() < a + 5) { printf("round %d: only %u accelerometer samples\n", i, (unsigned)(packets.size() - a)); return 1; } }
 accelService->command(false, text, 512); printf("%s: %u failed battery reads; %u touch reports, %u backlight writes, %u accelerometer samples between, all right; bus clears %u\n%s", silent ? "no address answer" : "status stays 0x302", gauge, touch, light, (unsigned)packets.size(), clears, text);
 CHECK(gauge == 300 && !clears && strstr(text, "stopped=0") && strstr(text, " errors=0 ")); return 0; }
