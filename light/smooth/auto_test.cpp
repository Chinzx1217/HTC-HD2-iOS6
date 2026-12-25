// PC test: the real IOS6LeoLight.h, IOS7LeoBacklight.cpp and leo_auto_light.h on a virtual clock, against a model of the chip
// and of what Backlight.plugin and IOKit of 6.1.6 do (read from their code). The phone's sensor and lamp are not tested by this.
#include <cstdarg>
#include <cmath>
#include "mock.h"
#undef IOLog
static bool verbose; static void IOLog(const char *f, ...) { if (!verbose) return; va_list a; va_start(a, f); vprintf(f, a); va_end(a); }

// ---- microP: sensor and lamp ----
static unsigned transfers, reads, lampWrites, adc = 55, lampOn, lampStep, failing, lampFailing; static uint64_t lastTransfer;
struct Seen { uint64_t t; int step; }; static std::vector<Seen> seenSteps; static bool sensorOn;
static int shown() { return lampOn ? (int)lampStep : -1; }
static void look() { if (seenSteps.empty() || seenSteps.back().step != shown()) seenSteps.push_back({T, shown()}); }
static int gate() { if (T - lastTransfer < 1500000) return LEO_TOUCH_NOT_READY; ++transfers; lastTransfer = T; T += 300000; if (failing) { --failing; return LEO_TOUCH_BUS_ERROR; } return 0; }
static int leo_touch_sensor_power(LeoTouchState *, uint32_t, uint32_t on) { int r = gate(); if (!r) sensorOn = on; return r; }
static int leo_touch_sensor_read(LeoTouchState *, uint32_t c, uint8_t *d, uint32_t, uint32_t) { int r = gate(); if (r) return r; CHECK(c == 0x33 && sensorOn); ++reads; d[0] = adc >> 8; d[1] = adc; return 0; }
extern "C" int ios6leo_hardware_backlight(uint32_t level);
extern "C" int ios6leo_hardware_backlight_step(uint32_t level);
#include "IOS6LeoLight.h"
#include "backlight_part.h"
int ios6leo_hardware_backlight(uint32_t level) { transfers += level ? 3 : 1; if (lampFailing) { --lampFailing; return -4; } lampOn = level != 0; if (level) lampStep = leo_backlight_step(level); look(); ++lampWrites; return 0; }
int ios6leo_hardware_backlight_step(uint32_t level) { CHECK(lampOn); ++transfers; if (lampFailing) { --lampFailing; return -4; } CHECK(abs((int)leo_backlight_step(level) - (int)lampStep) == 1); lampStep = leo_backlight_step(level); look(); ++lampWrites; return 0; }

// ---- iOS ----
static IOS7LeoBacklight *lamp; static IOS6LeoLightService *sensor;
static struct {
 double s = .5, a = .5, pending = .5, max = .7, factor = 1; bool sw = true; long last = -1; unsigned writes = 0;
 double level() { double lo = s <= .5 ? .1 * s : 1.8 * s - .85, hi = s <= .5 ? 1.8 * s + .05 : .1 * s + .9, v = sw ? lo + (hi - lo) * a : s; return v < 1 / 1024. ? 1 / 1024. : v > 1 ? 1 : v; }
 void write(bool slider, double period) { long b = (long)std::ceil((float)(factor * level() * 1024)); if (b == last && !slider) return; last = b; ++writes;
  OSDictionary *d = new OSDictionary; d->m["brightness"] = OSNumber::withNumber(b, 32); d->m["FadePeriod"] = OSNumber::withNumber(slider ? 0 : (unsigned)period, 32);
  if (slider) d->m["backlight-level"] = OSNumber::withNumber((unsigned)std::ceil((float)(s * 1024)), 32); lamp->setProperties(d); }
 void event(unsigned lux) { double v = lux > 5000 ? 1 : .202429 * std::log10((double)lux); pending = v; if (factor == 1 && v >= max) { a = v; max = std::fmin(.95, v < .15 ? .15 : v + .2); write(false, 40000); } }
 void slide(double v) { s = v; write(true, 0); }
 void setSwitch(bool on) { sw = on; write(false, 1805); }
 void dim(double f) { factor = f; write(false, 20000); }
 void interval(uint32_t us) { OSDictionary *d = new OSDictionary; d->m["ReportInterval"] = OSNumber::withNumber(us, 32); sensor->setProperties(d); }
 void off() { factor = 0; write(false, 0); ios6leo_display_power(0); interval(0); }
 void on() { ios6leo_display_power(1); factor = 1; a = pending; write(false, 0); interval(5500000); }
} ios;
static uint64_t tick; static size_t given;
static void run(double ms) { uint64_t end = T + (uint64_t)(ms * 1e6);
 for (;;) { dark = lamp->dark(); IOTimerEventSource *n = 0; for (IOTimerEventSource *t : IOTimerEventSource::all) if (t->at && (!n || t->at < n->at)) n = t;
  if (n && n->at <= tick && n->at <= end) { if (n->at > T) T = n->at; n->at = 0; n->f(n->o, n); while (given < packets.size()) { uint32_t v; memcpy(&v, packets[given++].b + 48, 4); ios.event(v); } }
  else if (tick <= end) { if (tick > T) T = tick; ios6leo_physical_power_tick(); tick = T + 20000000; } else break; }
 if (T < end) T = end; }
static std::string text; static void emit(const char *s) { CHECK(strlen(s) < 120); text += s; }
static void curve(const char *name, uint64_t from) { printf("%-46s", name); for (auto &x : seenSteps) if (x.t >= from) printf(" %.1fs:%d", (x.t - from) / 1e9, x.step); puts(""); }
static uint64_t mark(unsigned light) { uint64_t t = T; adc = light; return t; }
static double firstAfter(uint64_t t) { for (auto &x : seenSteps) if (x.t >= t) return (x.t - t) / 1e9; return 1e9; }
static double lastAfter(uint64_t t) { return seenSteps.back().t >= t ? (seenSteps.back().t - t) / 1e9 : 0; }
static void oneByOne(uint64_t t) { for (size_t i = 1; i < seenSteps.size(); i++) if (seenSteps[i].t >= t) CHECK(abs(seenSteps[i].step - seenSteps[i - 1].step) == 1); }

int main(int argc, char **argv) {
 int als = argc > 1 ? atoi(argv[1]) : 3; verbose = argc > 2;
 IOService platform; leoAuxBusOwner = new IOHIDEventService; leoAuxBusOwner->init(); leoAuxBusOwner->lock = IOLockAlloc(); leoAuxBusOwner->state.ready = 1;
 lamp = new IOS7LeoBacklight; CHECK(lamp->init()); leoBacklightController = lamp; tick = T; args["leo_als"] = als;
 ios6leo_register_light(&platform); sensor = leoLightService[0]; sensor->opened = true;
 ios6leo_display_power(1); ios.slide(.5); ios.interval(402000); run(1000); ios.interval(5500000); run(5000);
 CHECK(shown() == 6);
 if (als != 3) { // as before: only brighter, never darker
  adc = 0; run(60000); CHECK(shown() == 6); adc = 515; run(60000); int bright = shown(); adc = 0; run(60000); printf("leo_als=%d: dark 6, bright %d, dark again %d: not darker, as on the phone OK\n", als, bright, shown()); CHECK(shown() == bright && !ios6leo_auto_on); return 0; }
 CHECK(ios.a == 1 && ios.last == 973); ios6leo_light_command(0, " auto", emit); printf("%s", text.c_str()); CHECK(text.find("switch=1 slider=512 ios=973") != std::string::npos);

 // the room of phone-gl-9.txt
 uint64_t t = T; static const unsigned room[] = {55, 25, 65, 43, 67, 45, 70, 35, 70, 37, 63, 77, 72, 60, 58, 50}; for (unsigned r = 0; r < 3; r++) for (unsigned v : room) { adc = v; run(2300); } curve("room of the phone log, 110 s", t); CHECK(lastAfter(t) == 0);
 adc = 55; run(5000); t = mark(0); run(2000); adc = 55; run(8000); curve("hand passes for 2 s", t); CHECK(lastAfter(t) == 0);
 t = mark(0); unsigned n = transfers; run(15000); curve("covered", t); CHECK(shown() == 2 && firstAfter(t) >= 3 && firstAfter(t) < 4.6 && lastAfter(t) < 6.5); printf("  transfers in these 15 s: %u\n", transfers - n); oneByOne(t);
 t = mark(55); run(15000); curve("uncovered", t); CHECK(shown() == 6 && firstAfter(t) < 1.5 && lastAfter(t) < 2.2); oneByOne(t);
 double worst = 0, sum = 0; for (int i = 0; i < 40; i++) { adc = 55; run(20000 + i * 25); t = mark(240); run(9000); worst = std::fmax(worst, firstAfter(t)); sum += firstAfter(t); } printf("brighter, first step: mean %.2f s, worst %.2f s\n", sum / 40, worst); CHECK(worst < 1.5 && sum / 40 < 1.1);
 adc = 55; run(20000); t = mark(600); run(8000); curve("into the sun", t); CHECK(shown() == 9); oneByOne(t);
 t = mark(55); run(15000); curve("back into the room", t); CHECK(shown() == 6 || shown() == 7);
 t = mark(10); run(15000); curve("dim room", t); int dim = shown(); CHECK(dim >= 3 && dim <= 5);
 adc = 55; run(10000); n = transfers; run(100000); printf("steady light: %.2f transfers a second\n", (transfers - n) / 100.); CHECK(transfers - n <= 102);
 t = T; n = lampWrites; for (int i = 0; i < 300; i++) { adc = i & 1 ? 40 : 100; run(370); } curve("lamp that flickers 40 / 100, 111 s", t); CHECK(lampWrites - n <= 1);
 unsigned most = 0; t = T; n = lampWrites; for (int i = 0; i < 600; i++) { unsigned b = transfers; adc = (i * 7919u) % 600; run(1000); most = std::max(most, transfers - b); } printf("wild light for 600 s: %u lamp writes, at most %u transfers in a second\n", lampWrites - n, most); CHECK(most <= 8);

 // slider, switch, dimming, off and on
 adc = 55; run(15000); t = T; ios.slide(.8); CHECK(T - t < 1000000 && shown() == (int)leo_backlight_step((unsigned)(1024 * (.59 + .39 * .505)))); run(5000); int high = shown(); ios.slide(.1); run(5000); int low = shown(); ios.slide(.5); run(3000); printf("slider at once: 0.8 -> %d, 0.1 -> %d, 0.5 -> %d\n", high, low, shown()); CHECK(high > 6 && low < 6 && shown() == 6);
 ios.setSwitch(false); run(3000); CHECK(shown() == 6); t = T; n = transfers; for (unsigned v : {0u, 600u, 0u, 300u, 5u}) { adc = v; run(20000); } curve("switch off, light 0 / 600 / 0 / 300 / 5", t); CHECK(lastAfter(t) == 0); printf("  %.2f transfers a second\n", (transfers - n) / 100.); ios.slide(.9); CHECK(shown() == (int)leo_backlight_step(922)); ios.slide(.3); CHECK(shown() == (int)leo_backlight_step(308)); ios.slide(.5);
 adc = 0; run(6000); t = T; ios.setSwitch(true); run(6000); curve("switch on again in the dark", t); CHECK(shown() == 2); oneByOne(t);
 adc = 55; run(8000); t = T; ios.dim(.5); run(4000); int dimmed = shown(); ios.dim(1); run(4000); curve("iOS dims before the lock and back", t); CHECK(dimmed == 4 && shown() == 6);
 ios.off(); CHECK(shown() == -1); run(3000); n = transfers; adc = 0; run(60000); CHECK(transfers == n && shown() == -1); t = T; ios.on(); CHECK(shown() == 6); run(8000); curve("off in the light, on in the dark", t); CHECK(shown() == 2 && lastAfter(t) < 4.5);
 ios.off(); run(30000); adc = 600; t = T; ios.on(); run(8000); curve("off in the dark, on in the sun", t); CHECK(shown() == 9 && lastAfter(t) < 4);
 adc = 55; run(20000); ios.off(); run(5000); ios.on(); run(3000); CHECK(shown() >= 6);
 { uint64_t p = T / 1000000 * 1000000; ios6leo_physical_power_key(1, p); run(100); ios6leo_physical_power_key(0, T); CHECK(shown() == -1); adc = 0; run(1000); CHECK(shown() == -1); ios.off(); run(1000); adc = 55; ios.on(); run(5000); CHECK(shown() >= 5); } puts("power key OK");

 // faults
 adc = 0; run(15000); CHECK(shown() == 2); t = T; failing = 1000000; run(30000); curve("sensor dies in the dark", t); CHECK(shown() == 6); failing = 0; run(40000); CHECK(shown() == 2);
 lampFailing = 3; t = mark(600); run(20000); curve("bus refuses three lamp writes", t); CHECK(shown() == 9);
 ios.a = .5; ios.max = .7; ios.write(false, 0); run(45000); CHECK(ios.a == 1 && shown() == 9); puts("backboardd starts again: \"full sun\" within 30 s OK");
 for (int s = 1; s <= 100; s++) { ios.slide(s / 100.); CHECK(lamp->autoSwitch()); for (unsigned a = 0, last = 0; a <= 1024; a++) { LeoAutoLight l = lamp->autoCopy(); uint32_t v = leo_auto_level(&l, a); CHECK(v >= last && v >= 1 && v <= 1024); last = v; double e = (s <= 50 ? .001 * s : .018 * s - .85), h = (s <= 50 ? .018 * s + .05 : .001 * s + .9); CHECK(std::fabs(v - 1024 * (e + (h - e) * a / 1024.)) < 5); } if (s < 98) { ios.setSwitch(false); CHECK(!lamp->autoSwitch()); ios.setSwitch(true); CHECK(lamp->autoSwitch()); } } puts("the curve is iOS's for every slider place, and the switch is seen at each OK");
 puts("AUTO TESTS OK"); return 0;
}