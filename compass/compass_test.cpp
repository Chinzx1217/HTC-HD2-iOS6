// PC test: the real IOS6LeoCompass.h and the real compass functions of leo_touch_transport.c on a virtual clock.
// mock.h = first part of accel\tools\host_test.cpp (cut out by check.py); chip_bus.inc = the transport functions.
#include "mock.h"
enum { LEO_TOUCH_TIMEOUT = -3 };
typedef uint32_t u32;
static int accel_stub() { return LEO_TOUCH_ARGUMENT; }
static int leo_touch_gsensor_write(LeoTouchState *, uint32_t, const uint8_t *, uint32_t) { return accel_stub(); }
static int leo_touch_gsensor_read(LeoTouchState *, uint32_t, uint8_t *, uint32_t) { return accel_stub(); }

// ---- AKM8973 ----
struct Chip {
 uint8_t reg[256]; bool reset; uint64_t modeAt, readyAt; bool busy; int field[3], offset[3]; int way; bool dacWorks; bool dead;
 int code(int i) { uint8_t c = reg[0xe1 + i]; return c & 0x80 ? c & 0x7f : -(int)c; }
 void measure() { for (int i = 0; i < 3; i++) { int v = field[i] + offset[i] + (dacWorks ? way * 16 * code(i) : 0) + 128; reg[0xc2 + i] = v < 0 ? 0 : v > 255 ? 255 : v; } reg[0xc1] = 0x90; }
 void tick() { if (busy && T >= readyAt) { busy = false; reg[0xc0] = 1; reg[0xe0] = 3; measure(); } }
} chip;
static unsigned transfers, measurements; static uint64_t lastTransfer; static int failing;
#define LEO_TOUCH_GPIO1 2
static int gsensor_gate(LeoTouchState *s) { if (!s->ready || s->last_contacts) return LEO_TOUCH_NOT_READY; CHECK(leoAuxBusOwner->lock->n == 1 && !leoAuxBusOwner->previousDown); return T - lastTransfer < 1500000 ? LEO_TOUCH_NOT_READY : 0; }
static int gpio_write(LeoTouchState *, u32 pin, int high, int direction) { CHECK(pin == 107 && direction == 1); chip.reset = !high; if (!high) { memset(chip.reg + 0xc0, 0, 64); chip.reg[0xe0] = 3; chip.busy = false; } chip.modeAt = T; return 0; }
static void bus() { ++transfers; T += 300000; lastTransfer = T; chip.tick(); }
static int auxiliary_write_once(LeoTouchState *, u32 target, u32 reg, const uint8_t *d, u32 n) {
 bus(); CHECK(target == 0x1c); if (failing) { --failing; return LEO_TOUCH_BUS_ERROR; } CHECK(!chip.reset); CHECK(T - chip.modeAt >= 300000);
 if (reg == 0xe0) { chip.reg[0xe0] = d[0]; chip.modeAt = T; chip.busy = false; if (!d[0]) { chip.busy = true; chip.reg[0xc0] = 0; chip.readyAt = T + 12600000; ++measurements; } return 0; }
 CHECK(chip.reg[0xe0] == 3); for (u32 i = 0; i < n; i++) chip.reg[reg + i] = d[i]; return 0; }
static int auxiliary_read_once(LeoTouchState *, u32 target, u32 reg, uint8_t *d, u32 n) {
 bus(); CHECK(target == 0x1c); if (failing) { --failing; return LEO_TOUCH_BUS_ERROR; } CHECK(!chip.reset);
 if (reg == 0x66) CHECK(chip.reg[0xe0] == 2); for (u32 i = 0; i < n; i++) d[i] = chip.dead ? 0xff : chip.reg[reg + i]; if (reg == 0xc0) chip.reg[0xc0] = 0; return 0; }
static int auxiliary_complete(LeoTouchState *, u32, int r) { return r; }
static void bus_progress(LeoTouchState *) {}
#include "chip_bus.inc"
#include "IOS6LeoAccel.h"
#include "IOS6LeoCompass.h"

static void run(double ms) { uint64_t end = T + (uint64_t)(ms * 1e6); for (;;) { IOTimerEventSource *n = 0; for (IOTimerEventSource *t : IOTimerEventSource::all) if (t->at && (!n || t->at < n->at)) n = t; if (!n || n->at > end) break; if (n->at > T) T = n->at; n->at = 0; n->f(n->o, n); } if (T < end) T = end; }
static OSDictionary *prop(const char *k, uint32_t v) { OSDictionary *d = new OSDictionary; d->m[k] = OSNumber::withNumber(v, 32); return d; }
static int32_t word(const Packet &p, int at) { int32_t v; memcpy(&v, p.b + at, 4); return v; }
static bool is(const Packet &p, int x, int y, int z, int tol = 0) { return abs(word(p, 48) - x * 65536) <= tol * 65536 && abs(word(p, 52) - y * 65536) <= tol * 65536 && abs(word(p, 56) - z * 65536) <= tol * 65536; }
static void field(int x, int y, int z) { chip.field[0] = x; chip.field[1] = y; chip.field[2] = z; }

int main(int argc, char **argv) {
 IOService platform; char text[600]; leoAuxBusOwner = new IOHIDEventService; leoAuxBusOwner->init(); leoAuxBusOwner->lock = IOLockAlloc(); leoAuxBusOwner->state.ready = 1;
 memset(&chip, 0, sizeof(chip)); chip.way = 1; chip.dacWorks = true; chip.reg[0xe0] = 3; chip.reg[0x66] = 5; chip.reg[0x67] = 6; chip.reg[0x68] = 7;
 std::string mode = argc > 1 ? argv[1] : "";
 { LeoTouchState *s = &leoAuxBusOwner->state; uint8_t b[5] = {1}; IOLockLock(leoAuxBusOwner->lock);
   CHECK(leo_touch_compass_write(s, 0xe0, b, 1) == LEO_TOUCH_ARGUMENT && leo_touch_compass_write(s, 0x62, b, 1) == LEO_TOUCH_ARGUMENT && leo_touch_compass_read(s, 0xc0, b, 4) == LEO_TOUCH_ARGUMENT && !transfers); IOLockUnlock(leoAuxBusOwner->lock); }
 if (mode == "command") {
  ios6leo_register_compass(&platform); run(5000); CHECK(!transfers && !registered && !compassService);
  ios6leo_compass_command(false, text, 460); CHECK(!compassService && !transfers); field(24, 0, -32);
  ios6leo_compass_command(true, text, 460); run(1000); ios6leo_compass_command(false, text, 460); printf("%s", text);
  CHECK(!registered && !ios6leo_compass_published && packets.empty() && strstr(text, "raw x=24 y=0 z=-32") && strstr(text, "temp=20.0 C") && strstr(text, "gain=05,06,07"));
  run(31000); unsigned n = transfers; CHECK(chip.reg[0xe0] == 3); run(60000); CHECK(transfers == n);
  puts("compass read without leo_compass=1: values, nothing for iOS, silent after 30 s OK"); return 0; }
 args["leo_compass"] = 1; if (mode == "map") args["leo_cmap"] = 516;
 ios6leo_register_compass(&platform); IOS6LeoCompassService *s = compassService; CHECK(s && registered == 1 && ios6leo_compass_published);
 CHECK(s->p["PrimaryUsagePage"] == 0xff00 && s->p["PrimaryUsage"] == 10); run(10000); CHECK(!transfers);
 s->opened = true; field(10, 20, -40); s->setProperties(prop("ReportInterval", 100000)); run(3000);
 if (mode == "map") { CHECK(is(packets.back(), -20, 10, 40)); puts("leo_cmap=516 OK"); return 0; }
 CHECK(packets.size() >= 25 && packets.size() <= 31 && !memcmp(chip.reg + 0xe4, "\5\6\7", 3));
 const Packet &p = packets.back(); CHECK(word(p, 12) == 1 && word(p, 16) == 44 && word(p, 20) == 21 && is(p, 20, -10, -40));
 printf("100 ms asked: %u events in 3 s; event 21, 44 bytes, default map OK\n", (unsigned)packets.size());
 if (mode == "saturated" || mode == "reversed") {
  chip.way = mode == "reversed" ? -1 : 1; chip.offset[0] = 700; chip.offset[1] = -900; chip.offset[2] = 40; packets.clear(); measurements = 0; run(6000);
  s->command(false, text, 460); printf("%s", text); CHECK(!strstr(text, "searching") && packets.size() > 20);
  for (int i = 0; i < 3; i++) CHECK(chip.reg[0xc2 + i] > 18 && chip.reg[0xc2 + i] < 238); CHECK(chip.code(2) == 0);
  int32_t a[3] = {word(packets.back(), 48), word(packets.back(), 52), word(packets.back(), 56)};
  // y was in range before, so its base is its first DAC value 0: the event must now follow the true field + offset
  CHECK(is(packets.back(), 20 - 900, -(10 + 700), 0)); field(-30, 45, 10); run(500); CHECK(word(packets.back(), 52) - a[1] == 40 * 65536 && word(packets.back(), 48) - a[0] == 25 * 65536);
  puts("two axes at the end: range found, differences exact OK");
  size_t n = packets.size(); int32_t b0 = word(packets.back(), 48); s->setProperties(prop("IOHIDCompasssResetDAC", 1)); run(3000); s->command(false, text, 460); CHECK(!strstr(text, "searching") && packets.size() > n && word(packets.back(), 48) == b0);
  puts("new search asked by locationd: same value afterwards OK"); return 0; }
 if (mode == "stuck") { chip.dacWorks = false; chip.offset[0] = 500; run(1000); measurements = 0; packets.clear(); run(60000); printf("no working DAC: %u measurements, %u events in 60 s\n", measurements, (unsigned)packets.size()); CHECK(measurements < 700 && packets.size() > 300); return 0; }
 s->setProperties(prop("ReportInterval", 1000)); size_t a = packets.size(); run(3000); printf("1 ms asked: %u events a second\n", (unsigned)(packets.size() - a) / 3); CHECK(packets.size() - a <= 61);
 leoAuxBusOwner->previousDown = true; leoAuxBusOwner->state.last_contacts = 1; unsigned n = transfers; run(5000); CHECK(transfers == n);
 leoAuxBusOwner->previousDown = false; leoAuxBusOwner->state.last_contacts = 0; leoAuxBusOwner->state.releases++; run(140); CHECK(transfers == n); run(500); CHECK(transfers > n); puts("finger down: no traffic, and 150 ms after OK");
 dark = true; run(600); n = transfers; run(60000); CHECK(transfers == n && chip.reg[0xe0] == 3); dark = false; a = packets.size(); run(1500); CHECK(packets.size() > a + 10); puts("screen off: chip off, no traffic; back when lit OK");
 s->setProperties(prop("ReportInterval", 0)); run(600); n = transfers; run(60000); CHECK(transfers == n && chip.reg[0xe0] == 3); puts("nobody asks: chip off OK");
 s->setProperties(prop("ReportInterval", 50000)); run(1000); failing = 2; a = packets.size(); run(4000); s->command(false, text, 460); CHECK(packets.size() > a && strstr(text, "stopped=0")); puts("two bus errors: recovers OK");
 chip.dead = true; run(120000); s->command(false, text, 460); CHECK(strstr(text, "stopped=1")); n = transfers; run(60000); CHECK(transfers == n); printf("%schip gone: stops for this boot OK\nALL OK\n", text);
 return 0;
}
