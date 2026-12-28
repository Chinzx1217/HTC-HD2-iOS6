// How many values a second really come, how regular, with the accelerometer on the same bus, and that nothing is measured when nobody wants it.
// Argument: the rate that must be reached. Without: only show.
#include "chip_model.inc"
#include <algorithm>
struct Other : OSObject { int n; };          // the accelerometer: every 33.3 ms four transfers of 0.3 ms, 2 ms apart
static uint64_t otherStart; static bool otherOn;
static void otherTick(OSObject *o, IOTimerEventSource *t) {
 Other *a = (Other *)o; if (!otherOn) { t->setTimeoutMS(5); return; }
 T += 300000; lastTransfer = T;
 if (++a->n < 4) { t->at = T + 2000000; return; }
 a->n = 0; otherStart += 33334000; t->at = std::max(otherStart, T + 1000000); }
static uint64_t when(size_t i) { uint64_t v; memcpy(&v, packets[i].b, 8); return v; }
static double show(const char *what, unsigned ask) {
 IOS6LeoCompassService *s = compassService; s->setProperties(prop("ReportInterval", ask)); run(1000); size_t a = packets.size(); unsigned m = measurements; run(20000); size_t n = packets.size() - a;
 double low = 1e9, high = 0; for (size_t i = a + 1; i < packets.size(); i++) { double d = (when(i) - when(i - 1)) / 1e6; low = std::min(low, d); high = std::max(high, d); }
 printf("%-22s asked every %3u ms: %5.1f values a second, %4.1f to %4.1f ms apart, %u measurements for %u values\n", what, ask / 1000, n / 20.0, low, high, measurements - m, (unsigned)n); return n / 20.0; }
int main(int argc, char **argv) {
 double want = argc > 1 ? atof(argv[1]) : 0; IOService platform;
 leoAuxBusOwner = new IOHIDEventService; leoAuxBusOwner->init(); leoAuxBusOwner->lock = IOLockAlloc(); leoAuxBusOwner->state.ready = 1;
 memset(&chip, 0, sizeof(chip)); chip.way = 1; chip.dacWorks = true; chip.reg[0xe0] = 3; chip.reg[0x66] = 5; field(20, 30, -10);
 snprintf(bootLine, sizeof(bootLine), "leo_compass=1"); ios6leo_register_compass(&platform); IOS6LeoCompassService *s = compassService; CHECK(s); s->opened = true;
 Other *o = new Other; o->n = 0; IOTimerEventSource *t = IOTimerEventSource::timerEventSource(o, otherTick); t->setTimeoutMS(5);
 double a = show("compass alone", 25000); otherStart = T; otherOn = true; double b = show("with accelerometer", 25000); if (want) CHECK(a >= want * .98 && a <= want * 1.02 && b >= want * .95 && b <= want * 1.02);
 a = show("with accelerometer", 100000); if (want) CHECK(a > 9.8 && a < 10.2); a = show("with accelerometer", 200000); if (want) CHECK(a > 4.8 && a < 5.2);
 // the search: how long iOS gets no value when locationd asks for one in the middle
 s->setProperties(prop("ReportInterval", 25000)); run(1000); size_t k = packets.size(); s->setProperties(prop("IOHIDCompasssResetDAC", 1)); run(3000); double gap = 0; for (size_t i = k; i < packets.size(); i++) gap = std::max(gap, (when(i) - when(i - 1)) / 1e6); printf("new range search: %.0f ms without a value\n", gap);
 // a pause (finger down) is not caught up with a burst
 leoAuxBusOwner->previousDown = true; run(3000); leoAuxBusOwner->previousDown = false; run(300); k = packets.size(); run(1000); CHECK(packets.size() - k <= 42);
 dark = true; run(600); unsigned m = measurements; run(20000); CHECK(measurements == m); dark = false; run(1000); CHECK(measurements > m);
 s->setProperties(prop("ReportInterval", 0)); run(300); m = measurements; run(20000); CHECK(measurements == m); s->setProperties(prop("ReportInterval", 25000)); run(600); CHECK(measurements > m); s->opened = false; run(300); m = measurements; run(20000); CHECK(measurements == m);
 puts("no burst after a pause; screen dark, interval 0, reader closed: no measurement at all OK"); return 0; }