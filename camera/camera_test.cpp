// PC test: the real IOS6LeoCamera.h and the whole real leo_touch_transport.c against models of the I2C controller,
// the sensor, the modem clocks and the VFE. The models follow the Linux source, not a measured chip.
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include "IOS7LeoTouchTransport.h"
typedef uint32_t UInt32; typedef int boolean_t; typedef size_t IOByteCount; typedef uintptr_t vm_offset_t; typedef uint32_t IOOptionBits;
#define FALSE 0
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
#define IOLog(...) ((void)0)
#define bzero(p, n) memset(p, 0, n)
#define OSMemoryBarrier() ((void)0)
#define flush_dcache(a, b, c) ((void)0)
enum { kIODirectionInOut = 1, kIOMemoryPhysicallyContiguous = 2, kIOMemoryMapperNone = 4, kIOMapInhibitCache = 8 };
static bool OSCompareAndSwap(UInt32 a, UInt32 b, volatile UInt32 *p) { if (*p != a) return false; *p = b; return true; }
static int ml_set_interrupts_enabled(int) { return 1; }
static uint64_t T = 5000000000ULL;
static std::string mode; static bool bad(const char *m) { return mode == m; }
struct IOLock { int n; }; static void IOLockLock(IOLock *l) { CHECK(!l->n); l->n = 1; } static void IOLockUnlock(IOLock *l) { l->n = 0; }
static size_t heap; static void *IOMalloc(size_t n) { heap += n; return malloc(n); } static void IOFree(void *p, size_t n) { heap -= n; free(p); }

// ---- GPIO, clocks ----
static uint32_t gpio[0x1000 / 4]; static std::map<uint32_t, bool> clockOn; static uint32_t pinCfg[16]; static int vfeSource = -1; static bool resetHigh() { return gpio[0x814 / 4] >> 22 & 1 && gpio[0x834 / 4] >> 22 & 1; }
extern "C" int ios6leo_proc_comm(uint32_t cmd, uint32_t *a, uint32_t *b, uint32_t *st) {
 *st = 3; T += 1000000;
 switch (cmd) {
 case 37: { uint32_t pin = *a >> 4 & 0x3ff; CHECK(pin < 16); if (bad("pin") && pin == 9 && (*a & 1)) { *st = 4; return -1; } pinCfg[pin] = *a & ~0x3ff0u; return 0; }
 case 50: CHECK(*a == 40 || *a == 41 || *a == 24 || *a == 53); clockOn[*a] = true; return 0;
 case 51: CHECK(clockOn[*a]); clockOn[*a] = false; return 0;
 case 58: CHECK((*a == 40 && *b == 22) || (*a == 41 && *b == 5)); CHECK(!clockOn[*a]); return 0;
 case 67: *a = *a == 40 ? 24000 : bad("vfeclock") ? 0 : 96000; return 0;
 case 68: vfeSource = *a; return 0; }
 CHECK(!"command"); return -1; }

// ---- sensor behind the I2C controller ----
static uint8_t reg[65536]; static unsigned writes, reads; static int phase, got; static uint32_t addr; static bool error; static int left; static uint8_t fifo[2]; static int nacks;
static uint64_t outAt; static bool fingerDown;
static uint32_t i2cRead(uint32_t off) {
 if (off == 8) { uint32_t s = 0; if (phase) s |= 0x300; if (error) s |= 8; if (phase == 2 && left) s |= 2 | 3u << 11; return s; }
 if (off == 12) { CHECK(phase == 2 && left); uint8_t v = fifo[2 - left]; if (!--left) { phase = 0; ++reads; } return v; }
 return 0x300; }
static void i2cWrite(uint32_t off, uint32_t v) {
 if (off != 0) return;
 if (v & 0x100) {
  CHECK((v >> 1 & 0x7f) == 0x10);
  if (v & 0x200) { phase = 0; error = false; return; }              // address and stop: clean-up
  bool there = resetHigh() && clockOn[40] && !bad("dead"); if (nacks) { --nacks; there = false; }
  if (v & 1) { phase = 2; left = addr ? 1 : 2; fifo[2 - left] = reg[addr]; if (left == 2) fifo[1] = reg[1]; } else { phase = 1; got = 0; }
  if (!there) { error = true; } return; }
 if (phase == 2) { CHECK(v == 0x200); return; }
 CHECK(phase == 1); uint8_t b = v; if (got == 0) addr = b << 8; else if (got == 1) addr |= b; else { reg[addr] = b; ++writes; CHECK(addr != 0x3130 && addr != 0x3131); if (addr == 0x103) reg[0x100] = 0; }
 ++got; if (v & 0x200) { CHECK(got == 2 || got == 3); phase = 0; } }
static uint32_t rdReg(void *, uint32_t region, uint32_t off) { if (region == 0) return i2cRead(off); if (region == 2) { if (off == 0x864) return resetHigh() ? 1u << 22 : 0; return gpio[off / 4]; } return ~0u; }
static void wrReg(void *, uint32_t region, uint32_t off, uint32_t v) { T += 1000; if (region == 0) { i2cWrite(off, v); return; } if (region == 2) { CHECK(!((gpio[off / 4] ^ v) & ~(1u << 22))); CHECK(off == 0x814 || off == 0x834); gpio[off / 4] = v; } }
static uint64_t now(void *) { return T += 200; } static int delayUs(void *, uint32_t us) { T += us * 1000ull; return 1; }
struct IOService {};
class IOHIDEventService { public: IOLock *lock; LeoTouchState state; bool previousDown; static uint32_t readRegister(void *c, uint32_t r, uint32_t o) { return rdReg(c, r, o); } static void writeRegister(void *c, uint32_t r, uint32_t o, uint32_t v) { wrReg(c, r, o, v); } };
static IOHIDEventService *leoAuxBusOwner;

// ---- VFE ----
alignas(4096) static uint32_t vfe[1024], pad[1024]; static uint8_t *memory; static uint32_t memoryPA = 0x20000000; static bool running, halted; static uint64_t frameAt; static unsigned framesDone, vfeTouches;
static const unsigned goodEdges = 2;
static void drawFrame() {
 uint32_t cfg = vfe[0x114 / 4], rows = vfe[0x48 / 4] & 0xfff, words = vfe[0x48 / 4] >> 16 & 0x3ff, inc = vfe[0x4c / 4] >> 16 & 0xfff, w = (vfe[0x120 / 4] & 0x3fff) - (vfe[0x120 / 4] >> 16 & 0x3fff) + 1;
 if (!(cfg & 1u << 10)) { CHECK(!vfe[0x2c / 4]); return; }
 CHECK(vfe[0x2c / 4] == 0x520 && w == words * 6 && vfe[0x40 / 4] == memoryPA && vfe[0x44 / 4] == memoryPA && rows * inc * 8 <= 0x68000);
 for (uint32_t y = 0; y < rows - (bad("short") ? 5 : 0); y++) for (uint32_t x = 0; x < words; x++) { uint64_t v = 0; for (int i = 0; i < 6; i++) { uint32_t px = (y & 1 ? 600 : 100) + ((x * 6 + i) & 1 ? 50 : 0) + (x * 6 + i) / 8; v |= (uint64_t)px << 10 * i; } memcpy(memory + y * inc * 8 + x * 8, &v, 8); }
 if (bad("overrun")) memory[0x65400 + 8] = 1; }
static void vfeTick() {                                             // after every register access and every sleep
 ++vfeTouches; CHECK(clockOn[41] && clockOn[24] && clockOn[53]);
 if (vfe[1]) { running = false; vfe[8] = vfe[1] == 0x3ff ? 1u << 9 : 0; vfe[1] = 0; }
 if (vfe[7]) { vfe[8] &= ~vfe[7]; vfe[7] = 0; }
 CHECK(!vfe[6]);                                                    // no interrupt is ever enabled
 if (vfe[0x110 / 4]) { if (vfe[0x110 / 4] == 5) { running = true; frameAt = T + 33000000; CHECK(vfeSource == 1); } else if (vfe[0x110 / 4] == 2) running = false; vfe[0x110 / 4] = 0; }
 if (vfe[0x104 / 4] == 1 && !running) vfe[0x10c / 4] = bad("nohalt") ? 0 : 0x20; else vfe[0x10c / 4] = 0;
 while (running && reg[0x100] == 1 && resetHigh() && T >= frameAt) {
  frameAt += 33000000; bool good = (vfe[0x114 / 4] >> 1 & 3) == goodEdges; ++framesDone; vfe[0x134 / 4] = good ? 1296u | 972u << 16 : 0x80000000u | 700; if (!good) { vfe[8] |= 3; continue; }
  vfe[8] |= 0xa; if (vfe[0x24 / 4] & 2) { drawFrame(); vfe[8] |= 1u << 18; } } }
static void sync_() { if (clockOn[41]) vfeTick(); }
#define CAM_SYNC() sync_()
static void IOSleep(unsigned ms) { while (ms--) { T += 1000000; if (clockOn[41]) vfeTick(); } }
struct IOMemoryMap { void *p; void *getAddress() { return p; } };
struct IOMemoryDescriptor { uint32_t pa; static IOMemoryDescriptor *withPhysicalAddress(uint32_t a, int, int) { IOMemoryDescriptor *d = new IOMemoryDescriptor; d->pa = a; return d; } IOMemoryMap *map(int) { CHECK(pa == 0xa0f00000 || pa == 0xaa500000); return new IOMemoryMap{pa == 0xa0f00000 ? vfe : pad}; } };
static int buffers;
struct IOBufferMemoryDescriptor { static IOBufferMemoryDescriptor *withOptions(int, size_t n, int) { if (bad("nomem")) return 0; CHECK(n == 0x68000); memory = (uint8_t *)calloc(1, n); ++buffers; return new IOBufferMemoryDescriptor; } void *getBytesNoCopy() { return memory; } uint64_t getPhysicalSegment(uint32_t at, IOByteCount *n, int) { *n = 4096; return memoryPA + at; }
 void release() { CHECK(!running); for (size_t i = 0; i < 0x68000; i++) CHECK(!memory[i]); free(memory); memory = 0; --buffers; } };
#define CAMERA_PC_TEST
static int bootArg = -1; static bool PE_parse_boot_argn(const char *n, void *o, int) { CHECK(!strcmp(n, "leo_camera")); if (bootArg < 0) return false; *(int *)o = bootArg; return true; }
#include "IOS6LeoCamera.h"

static std::string text; static void emit(const char *s) { text += s; }
static int go(int stage, unsigned e = 0) { text.clear(); int r = ios6leo_camera_run(stage, e, emit); if (stage != 4 && r != -4) printf("%s-> %d\n", text.c_str(), r); return r; }
static void quiet() { CHECK(!resetHigh()); CHECK(gpio[0x834 / 4] >> 22 & 1); for (auto &c : clockOn) CHECK(!c.second); for (int i = 0; i < 16; i++) CHECK((pinCfg[i] & 0xf) == 0); CHECK(!buffers && !leoAuxBusOwner->lock->n); }
int main(int argc, char **argv) {
 mode = argc > 1 ? argv[1] : ""; std::string m = mode; mode = "";
 leoAuxBusOwner = new IOHIDEventService(); leoAuxBusOwner->lock = new IOLock(); leoAuxBusOwner->previousDown = false;
 LeoTouchState &s = leoAuxBusOwner->state; memset(&s, 0, sizeof(s)); s.io = LeoTouchIO{0, rdReg, wrReg, now, delayUs, 4096, 0}; s.ready = 1; gpio[0x858 / 4] = ~0u; gpio[0x814 / 4] = 0x0a000001; gpio[0x834 / 4] = 0x0a000003;
 reg[0] = 0x3e; reg[1] = 0x2f; reg[2] = m == "evt4" ? 0x41 : 0x52; pad[0] = 0xffe0ffff;
 uint8_t b[2] = {0, 0}; CHECK(leo_touch_camera_write(&s, 0x3130, 1) == LEO_TOUCH_ARGUMENT && leo_touch_camera_write(&s, 0x3131, 1) == LEO_TOUCH_ARGUMENT && leo_touch_camera_write(&s, 0x9000, 1) == LEO_TOUCH_ARGUMENT && leo_touch_camera_read(&s, 1, b, 2) == LEO_TOUCH_ARGUMENT && !writes);
 for (bootArg = -1; bootArg < 1; bootArg++) for (int i = 0; i < 5; i++) CHECK(go(i) == -4);
 CHECK(!writes && !reads && clockOn.empty() && gpio[0x814 / 4] == 0x0a000001 && gpio[0x834 / 4] == 0x0a000003);
 CHECK(go(0) == 0 && go(2) == -2 && go(3) == -2 && !writes && !reads && clockOn.empty());
 if (m == "dead" || m == "pin") { mode = m; CHECK(go(1) == -3); quiet(); CHECK(s.ready); CHECK(go(3) == -2); puts("OK"); return 0; }
 if (m == "finger") { leoAuxBusOwner->previousDown = true; CHECK(go(1) == -3); CHECK(!reads); quiet(); leoAuxBusOwner->previousDown = false; }
 nacks = m == "nack" ? 2 : 0; CHECK(go(1) == 0); quiet(); CHECK(!writes && !vfeTouches && reads == 2 && s.ready); CHECK(strstr(text.c_str(), m == "evt4" ? "EVT4" : "EVT5"));
 mode = m;
 if (m == "vfeclock") { CHECK(go(2) == -3); CHECK(!vfeTouches || vfeTouches < 200); quiet(); puts("OK"); return 0; }
 if (m == "nomem") { CHECK(go(3) == -2); quiet(); puts("OK"); return 0; }
 if (m == "nohalt") { CHECK(go(3, goodEdges) == -3); CHECK(buffers == 1 && clockOn[24] && clockOn[41] && clockOn[53] && !clockOn[40] && !resetHigh()); CHECK(go(1) == -2 && go(3) == -2); puts("OK"); return 0; }
 CHECK(go(2) == 0); quiet(); CHECK(strstr(text.c_str(), "edges=2") && strstr(text.c_str(), "pixels=1296 lines=972")); CHECK(reg[0x307] == (m == "evt4" ? 0x83 : 0xa6)); CHECK(go(3, 0) == -3); quiet();
 int r = go(3, goodEdges); quiet(); if (m == "short" || m == "overrun") { CHECK(r == -3); CHECK(strstr(text.c_str(), m == "short" ? "not written=1080" : "guard damaged=1")); puts("OK"); return 0; }
 CHECK(!r && strstr(text.c_str(), "not written=0") && strstr(text.c_str(), "guard damaged=0") && strstr(text.c_str(), "colour 0: min=100 max=180") && strstr(text.c_str(), "colour 3: min=650 max=730"));
 CHECK(heap == 162 * 120); CHECK(go(4) == 0 && !heap); CHECK(text.size() > 38000 && strstr(text.c_str(), "CAMERA-DUMP 162 120\n") && strstr(text.c_str(), "CAMERA-END")); if (argc > 2) { FILE *f = fopen(argv[2], "wb"); fputs(text.c_str(), f); fclose(f); }
 CHECK(go(4) == 0 && text == "no picture kept\n"); CHECK((gpio[0x814 / 4] & ~(1u << 22)) == 0x0a000001);
 puts("ALL OK"); return 0; }
