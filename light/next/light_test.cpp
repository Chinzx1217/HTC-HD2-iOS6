// PC test: the real IOS6LeoLight.h on a virtual clock. The sensor is a model; the phone's sensor is not tested by this.
#include <cstdarg>
#include "mock.h"
#undef IOLog
static std::string logged;
static void IOLog(const char *f, ...) { char t[400]; va_list a; va_start(a, f); vsnprintf(t, sizeof(t), f, a); va_end(a); logged += t; }
static unsigned seen(const std::string &s, const char *w) { unsigned n = 0; for (size_t p = 0; (p = s.find(w, p)) != std::string::npos; p++) ++n; return n; }

// ---- microP + CM3602 ----
static struct { unsigned on, adc, far; } chip; static uint64_t lastTransfer, lightOn; static int failing, wrongWay; static unsigned transfers, reads;
static int gate() { CHECK(leoAuxBusOwner->lock->n == 1); if (T - lastTransfer < 1500000) return LEO_TOUCH_NOT_READY; ++transfers; lastTransfer = T; T += 300000; leoAuxBusOwner->state.last_diagnostic = 0; if (failing) { --failing; leoAuxBusOwner->state.last_diagnostic = 0x040303c8; return LEO_TOUCH_BUS_ERROR; } return 0; }
static int leo_touch_sensor_power(LeoTouchState *, uint32_t bit, uint32_t on) { CHECK(bit == 1 || bit == 2); int r = gate(); if (!r) { if (on && bit == 2) lightOn = T; chip.on = on ? chip.on | bit : chip.on & ~bit; } return r; }
static int leo_touch_sensor_read(LeoTouchState *, uint32_t c, uint8_t *d, uint32_t n, uint32_t way) {
 CHECK(way <= 2); int r = gate(); if (r) return r; ++reads;
 if (c == 0x30) { CHECK(n == 2); d[0] = 5; d[1] = 0x71; return 0; }
 if (c == 0x33) { CHECK(n == 2 && (chip.on & 2) && T - lightOn >= 1000000000ULL); if (way == 1 || (wrongWay && way == 0)) { leoAuxBusOwner->state.last_diagnostic = 0x040303c8; return LEO_TOUCH_BUS_ERROR; } d[0] = chip.adc >> 8; d[1] = chip.adc; }
 else { CHECK(c == 0x83 && n == 3); d[1] = 0xfe | chip.far; }
 return 0; }
#include "IOS6LeoLight.h"

static void run(double ms) { uint64_t end = T + (uint64_t)(ms * 1e6); for (;;) { IOTimerEventSource *n = 0; for (IOTimerEventSource *t : IOTimerEventSource::all) if (t->at && (!n || t->at < n->at)) n = t; if (!n || n->at > end) break; if (n->at > T) T = n->at; n->at = 0; n->f(n->o, n); } if (T < end) T = end; }
static OSDictionary *prop(const char *k, uint32_t v) { OSDictionary *d = new OSDictionary; d->m[k] = OSNumber::withNumber(v, 32); return d; }
static uint32_t word(const Packet &p, int at) { uint32_t v; memcpy(&v, p.b + at, 4); return v; }
static std::string said; static void emit(const char *s) { CHECK(strlen(s) < 120); said += s; }
static std::string say(unsigned which, const char *c) { said.clear(); ios6leo_light_command(which, c, emit); return said; }
static bool has(const std::string &s, const char *w) { return s.find(w) != std::string::npos; }

int main() {
 IOService platform; leo_check_sensor k;
 leoAuxBusOwner = new IOHIDEventService; leoAuxBusOwner->init(); leoAuxBusOwner->lock = IOLockAlloc(); leoAuxBusOwner->state.ready = 1; chip.far = 1; chip.adc = 100;

 ios6leo_register_light(&platform); run(5000); CHECK(!transfers && !registered && has(say(0, ""), "not running")); ios6leo_light_look(0, &k); CHECK(!k.have && k.raw == -1 && k.age_ms == -1);
 CHECK(ios6leo_light_probe(0, 0) == 0 && ios6leo_light_probe(2, 5) == -1 && !leoLightService[0]); puts("no boot argument: nothing runs OK");
 CHECK(has(say(0, " read"), "no value")); logged.clear(); run(10000); printf("%s%s", logged.substr(0, 120).c_str(), say(0, "").c_str());
 CHECK(has(said, "raw=100 of 1023") && has(said, "errors=0 retried=0") && packets.empty() && seen(logged, "light: raw=100") >= 8);
 ios6leo_light_look(0, &k); CHECK(k.have && k.raw == 100 && k.lux == (int)leo_light_lux(100) && k.age_ms < 1100 && k.reading == 1 && !k.last_error); run(30000); CHECK(chip.on == 0); ios6leo_light_look(0, &k); CHECK(!k.reading && k.age_ms > 5000);
 unsigned n = transfers; run(60000); CHECK(transfers == n); puts("light read: 30 s of values, a line a second, then off OK");
 CHECK(ios6leo_light_probe(0, 500) == 0); run(5000); CHECK(chip.on == 2); CHECK(ios6leo_light_probe(0, 0) == 0); run(1100); CHECK(chip.on == 0); puts("probe: begins, ends at once when told OK");

 logged.clear(); say(0, " test"); run(8000); printf("%s", logged.c_str());
 CHECK(has(logged, "command 33 as Linux: good 5 of 5, last bytes 00 64") && has(logged, "command 33 old, STOP: good 0 of 5") && has(logged, "at=reply") && has(logged, "command 30 as Linux: good 5 of 5, last bytes 05 71") && has(logged, "light test: end") && seen(logged, "good") == 7); run(30000);
 wrongWay = 1; logged.clear(); say(0, " test"); run(8000); CHECK(has(logged, "command 33 as Linux: good 0 of 5") && has(logged, "command 33 STOP+5 ms: good 5 of 5")); run(1); say(0, " way 2"); say(0, " read"); run(4000); CHECK(has(say(0, ""), "raw=100")); wrongWay = 0; say(0, " way 0"); run(30000);
 CHECK(has(say(0, " way 3"), "usage") && has(say(0, " way"), "usage") && has(say(1, " test"), "usage") && has(say(0, " reading"), "usage")); puts("light test names the way that works; way N uses it OK");

 // with the boot arguments
 leoLightService[0] = 0; IOTimerEventSource::all.clear(); args["leo_als"] = args["leo_prox"] = 1; ios6leo_register_light(&platform); CHECK(registered == 2 && !leoLightToIos); packets.clear();
 IOS6LeoLightService *l = leoLightService[0], *p = leoLightService[1]; n = transfers; l->opened = p->opened = true; run(5000); CHECK(transfers == n && p->p["Placement"] == 1 && p->p["PrimaryUsage"] == 8 && l->p["PrimaryUsage"] == 4);
 CHECK(!l->setProperties(prop("ReportInterval", 5500000))); run(10000); CHECK(packets.empty() && has(say(0, ""), "raw=100")); puts("leo_als=1: read, but iOS hears nothing OK");
 chip.adc = 0; say(0, " on"); run(3000); chip.adc = 0; packets.clear();
 { IOS6LeoLightService *s = l; (void)s; } chip.adc = 100; run(4000); CHECK(!packets.empty()); CHECK(word(packets.back(), 12) == 1 && word(packets.back(), 16) == 56 && word(packets.back(), 20) == 12 && word(packets.back(), 48) == leo_light_lux(100));
 packets.clear(); run(10000); CHECK(packets.empty()); chip.adc = 400; run(900); chip.adc = 100; run(3000); CHECK(packets.empty()); for (int i = 0; i < 20; i++) { chip.adc = i & 1 ? 20 : 500; run(1000); } CHECK(packets.size() <= 1); size_t few = packets.size();
 chip.adc = 400; run(4500); CHECK(packets.size() > few && word(packets.back(), 48) == leo_light_lux(400)); puts("light on: lasting changes only; a shadow or a flickering lamp moves nothing OK");
 uint32_t last = 0; for (unsigned a = 0; a < 1024; a++) { uint32_t v = leo_light_lux(a); CHECK(v >= last && v >= 1 && v <= 10240); last = v; }
 dark = true; run(3000); CHECK(chip.on == 0); n = transfers; run(20000); CHECK(transfers == n); dark = false; run(3000); CHECK(chip.on == 2); puts("off with the screen, back with it OK");

 // retries and errors
 std::string s = say(0, ""); failing = 9; packets.clear(); logged.clear(); run(2000); ios6leo_light_look(0, &k); CHECK(k.raw == 400 && !k.last_error && has(say(0, ""), "errors=0 retried=9") && !has(logged, "error=")); puts("9 refusals: 5 ms apart, then the value, no error OK");
 failing = 11; run(1500); CHECK(has(say(0, ""), "errors=1")); run(5000); ios6leo_light_look(0, &k); CHECK(k.raw == 400 && k.errors == 1 && !k.last_error);
 failing = 1000000; packets.clear(); run(60000); ios6leo_light_look(0, &k); printf("%s", say(0, "").c_str()); CHECK(k.raw == -1 && k.lux == -1 && k.age_ms == -1 && k.last_error == -4 && has(said, "no value") && has(said, "at=reply command=33") && packets.empty());
 n = transfers; run(300000); CHECK(transfers - n <= 11 * 11); failing = 0; run(31000); ios6leo_light_look(0, &k); CHECK(k.raw == 400); puts("dead sensor: \"no value\", nothing for iOS, few tries, and it comes back by itself OK");
 chip.adc = 0xffff; run(20000); ios6leo_light_look(0, &k); CHECK(k.raw == -1 && k.last_error == -5 && has(say(0, ""), "value out of range")); chip.adc = 400; run(40000); puts("ones on an empty bus are an error, not bright light OK");

 // proximity
 say(0, " off"); packets.clear(); CHECK(!p->setProperties(prop("InputDetectionMode", 3))); run(500); CHECK(chip.on == 3 && packets.size() == 1 && word(packets[0], 16) == 40 && word(packets[0], 20) == 14 && word(packets[0], 48) == 0); ios6leo_light_look(1, &k); CHECK(k.raw == 0 && k.lux == -1);
 chip.far = 0; run(250); CHECK(packets.size() == 2 && word(packets[1], 48) == 0x40); ios6leo_light_look(1, &k); CHECK(k.raw == 1); dark = true; run(3000); CHECK(chip.on == 3); chip.far = 1; run(250); CHECK(packets.size() == 3 && word(packets[2], 48) == 0); puts("proximity: near and far, also with the screen off OK");
 chip.far = 0; run(300); CHECK(word(packets.back(), 48) == 0x40); failing = 1000000; run(1500); CHECK(word(packets.back(), 48) == 0); ios6leo_light_look(1, &k); CHECK(k.raw == -1); failing = 0; chip.far = 1; run(4000); puts("proximity fails while near: \"far\" within 1.5 s, the screen is free OK");
 CHECK(!p->setProperties(prop("InputDetectionMode", 0))); run(1000); CHECK(chip.on == 0);
 leoLightService[1] = 0; leoLightPublished[1] = false; IOTimerEventSource::all.clear(); args.clear(); ios6leo_light_make(1, true); p = leoLightService[1]; p->opened = true; chip.far = 0; packets.clear(); p->setProperties(prop("InputDetectionMode", 3)); run(2000); CHECK(packets.empty()); chip.far = 1; run(300); chip.far = 0; run(300); CHECK(word(packets.back(), 48) == 0x40); puts("a sensor that never said \"far\" cannot switch the screen off OK");
 leoLightService[0] = 0; IOTimerEventSource::all.clear(); ios6leo_light_make(0, true); l = leoLightService[0]; l->opened = true; dark = false; leoLightToIos = 1; chip.adc = 0; packets.clear(); l->setProperties(prop("ReportInterval", 5500000)); run(20000); ios6leo_light_look(0, &k); CHECK(packets.empty() && k.raw == 0); chip.adc = 100; run(4000); CHECK(packets.size() == 1); puts("only zeros since the start: shown as 0, but iOS does not dim OK");
 puts("LIGHT TESTS OK"); return 0;
}
