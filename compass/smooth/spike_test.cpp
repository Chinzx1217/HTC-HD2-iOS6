// spike_test.cpp   the driver with apply_spike.py: one wild value alone never reaches iOS, two do; a quick turn and a start from nothing lose nothing.
#include <bits/stdc++.h>
#define class struct /* the test looks at the driver's own counters */
#include "chip_model.inc"
static int far(size_t i, size_t j) { int m = 0; for (int k = 48; k < 60; k += 4) m = std::max(m, abs(word(packets[i], k) - word(packets[j], k)) / 65536); return m; }
int main() {
 IOService platform; leoAuxBusOwner = new IOHIDEventService; leoAuxBusOwner->init(); leoAuxBusOwner->lock = IOLockAlloc(); leoAuxBusOwner->state.ready = 1;
 memset(&chip, 0, sizeof(chip)); chip.way = 1; chip.dacWorks = true; chip.reg[0xe0] = 3; chip.reg[0x66] = 5; field(20, 30, -10);
 snprintf(bootLine, sizeof(bootLine), "leo_compass=1 leo_cbias=0,0,0@-7,-1,-1"); chip.offset[0] = 116; ios6leo_register_compass(&platform);
 IOS6LeoCompassService *s = compassService; CHECK(s); s->opened = true; s->setProperties(prop("ReportInterval", 25000)); run(2000);
 size_t a = packets.size(); CHECK(a > 60 && s->searches == 0 && s->dac[0] == -7 && s->dac[1] == -1 && s->dac[2] == -1);
 size_t k = packets.size(); s->setProperties(prop("IOHIDCompasssResetDAC", 1)); run(1000); CHECK(packets.size() - k >= 38 && s->searches == 0);
 puts("boot word leo_cbias=0,0,0@-7,-1,-1: that range from the start, no search, also when locationd asks for one OK");
 k = packets.size(); size_t before = k - 1;
 unsigned m = measurements; field(80, 30, -10); while (measurements == m) run(1); run(14); field(20, 30, -10); run(500);
 int off = 0; for (size_t i = k; i < packets.size(); i++) off += far(i, before) > 3; printf("one wild value: %d reach iOS, %u left out\n", off, s->spikes); CHECK(off == 0 && s->spikes == 1);
 k = packets.size(); field(80, 30, -10); run(1000); CHECK(far(packets.size() - 1, before) > 50 && packets.size() - k >= 38 && s->spikes == 2); puts("a magnet comes near: the second value is passed on OK");
 field(20, 30, -10); run(1000); unsigned n = s->spikes; k = packets.size();
 for (int i = 0; i < 400; i++) { double w = i * .025 * 600 * 3.14159265 / 180; field((int)lround(40 * sin(w)), (int)lround(40 * cos(w)), -10); run(25); }
 printf("600 degrees a second: %u values in 10 s, %u left out\n", (unsigned)(packets.size() - k), s->spikes - n); CHECK(s->spikes == n && packets.size() - k >= 390); puts("ALL OK"); return 0; }
