// PC test: the real leo_touch_transport.c on a model of the QSD8250 I2C controller, with the reading thread held up.
// The model is mine: one byte = 90 us; in a read the clock stands while a byte waits; LAST before the second-last byte
// is taken ends the read; an address written while a byte waits stays in the register; an error bit is seen once.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
#include "leo_touch_transport.c"
static uint64_t T = 1000000000ULL; static unsigned ops, holdAt; static uint64_t holdNs; static bool nack, stuck; static unsigned clears;
static struct Bus { bool active, reading, last, rx, error; uint64_t done; unsigned next; uint8_t data; int pending;
 void step() {
  if (stuck) return;
  if (active && reading && !rx && T >= done) { data = (uint8_t)(0x40 + next++); rx = true; if (last) active = false; }
  while (active && !reading && T >= done) { if (pending >= 0) { int v = pending; pending = -1; start(v, done); } else if (last) active = false; else break; }
  if (active && reading && !rx && T >= done) { data = (uint8_t)(0x40 + next++); rx = true; if (last) active = false; } }
 void start(int v, uint64_t from) { active = true; last = (v & 0x200) != 0; if (v & 0x100) { reading = v & 1; next = 0; if (nack) { error = true; nack = false; active = false; return; } } done = from + 90000; }
 void write(uint32_t v) { step(); if (v == 0x200 && reading && active) { last = true; return; } if (active) pending = (int)v; else { error = false; start((int)v, T); } }
 uint32_t status() { step(); bool error = this->error; this->error = false; return (active ? 0x300 : 0) | (rx ? 2 : 0) | (pending >= 0 ? 1 : 0) | (error ? 8 : 0) | (reading && active ? 3U << 11 : 0); }
 uint32_t read() { step(); uint8_t d = data; if (rx) { rx = false; if (active) done = T + 90000; } return d; } } bus;
static void tick() { T += 500; if (++ops == holdAt) T += holdNs; }
static uint32_t rdr(void *, uint32_t region, uint32_t off) { tick(); if (region == 2) return off == 0x858 ? 1U << 24 : 0; if (region) return 0; return off == 8 ? bus.status() : off == 12 ? bus.read() : off == 16 ? 0x100 : 0; }
static void wrr(void *, uint32_t region, uint32_t off, uint32_t v) { tick(); if (!region && !off) bus.write(v); }
static uint64_t now(void *) { return T; }
static int wait(void *, uint32_t us) { T += us * 1000ULL; return 1; }
static int clear(void *) { ++clears; stuck = false; memset(&bus, 0, sizeof(bus)); bus.pending = -1; return 0; }
static LeoTouchState s;
static void setup() { memset(&s, 0, sizeof(s)); memset(&bus, 0, sizeof(bus)); bus.pending = -1; s.ready = 1; s.io.read = rdr; s.io.write = wrr; s.io.now_ns = now; s.io.delay_us = wait; s.io.poll_bound = 262144; s.io.recover_bus = clear; ops = holdAt = clears = 0; holdNs = 0; nack = stuck = false; T += 1000000000ULL; }
int main() {
 uint8_t b[10]; setup(); CHECK(leo_touch_gsensor_read(&s, 0x79, b, 2) == 0 && b[0] == 0x40 && b[1] == 0x41); unsigned total = ops;
 unsigned bad = 0, off = 0, wrong = 0;
 for (unsigned at = 1; at <= total; at++) { setup(); holdAt = at; holdNs = 25000000; int r = leo_touch_gsensor_read(&s, 0x79, b, 2); holdAt = 0; bad += r != 0; off += !s.ready; if (!r && (b[0] != 0x40 || b[1] != 0x41)) ++wrong;
  if (s.ready) { T += 5000000; r = leo_touch_gsensor_read(&s, 0x78, b, 2); if (r || b[0] != 0x40 || b[1] != 0x41) ++wrong; } }
 printf("reading thread held up 25 ms at each of %u places: %u errors, %u of them leave the bus locked, %u wrong values\n", total, bad, off, wrong);
 unsigned touchBad = 0; setup(); LeoTouchReport rep; s.high_polls = 9; (void)leo_touch_transport_poll(&s, &rep); total = ops;
 for (unsigned at = 1; at <= total; at++) { setup(); s.high_polls = 9; holdAt = at; holdNs = 25000000; int r = leo_touch_transport_poll(&s, &rep); touchBad += r == LEO_TOUCH_TIMEOUT; }
 printf("the same in the 9-byte touch report, %u places: %u reports lost\n", total, touchBad);
 setup(); nack = true; int r = leo_touch_gsensor_read(&s, 0x79, b, 2); CHECK(r == LEO_TOUCH_BUS_ERROR && s.ready); T += 5000000; CHECK(leo_touch_gsensor_read(&s, 0x79, b, 2) == 0 && b[1] == 0x41); puts("busy answer: error, bus free, next read right OK");
 setup(); bus.active = stuck = true; uint64_t t0 = T; r = leo_touch_gsensor_read(&s, 0x79, b, 2); CHECK(r == LEO_TOUCH_TIMEOUT && !s.ready); printf("really stuck bus: timeout after %u ms, bus given to recovery\n", (unsigned)((T - t0) / 1000000));
 (void)leo_touch_transport_poll(&s, &rep); CHECK(s.ready && clears == 1); T += 5000000; CHECK(leo_touch_gsensor_read(&s, 0x79, b, 2) == 0 && b[1] == 0x41); puts("next touch poll clears it, sensor read right again OK");
#ifdef NEW
 CHECK(!bad && !off && !wrong && !touchBad);
#endif
 return 0; }
