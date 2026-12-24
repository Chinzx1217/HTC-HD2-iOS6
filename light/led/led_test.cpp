// PC test: the real light part of the patched IOS6LeoAlerts.cpp (light.inc, cut out by check.py) on a virtual clock.
// It proves what is sent and when, not what the lamp does.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static uint64_t T = 100000000000ULL; static uint64_t nowNs() { return T; }
static void OSMemoryBarrier() {} static void motorCheck() {} static void ios6leo_keylight_notice() {}
static int ledPolicy, ledBoot; static volatile bool ledAsked, ledTold; static uint32_t ledReports;
static bool dark, finger; static int broken; static unsigned lamp, writes;
static int ios6leo_display_is_dark() { return dark; } static unsigned ios6leo_input_count() { return 0; }
static int ios6leo_hardware_led(unsigned m) { CHECK(m <= 4); if (finger) return -7; if (broken) { --broken; return -4; } lamp = m; ++writes; return 0; }
struct leo_check_state { uint32_t have, led, led_errors; };
enum { LEO_C_LED_SECONDS = 10, LEO_CH_LED = 3 };
#include "light.inc"

static uint32_t cable; static std::string seen;
static void run(unsigned s) { seen.clear(); while (s--) { T += 1000000000ULL; ios6leo_alerts_tick(true, cable); seen += "0GACF"[lamp]; } }
static std::string say(unsigned m) { char t[260]; ios6leo_led_command(m, t, 260); return t; }

int main() {
 run(100); CHECK(!writes); puts("no leo_led: nothing is sent OK");
 ledPolicy = ledBoot = 2; run(3); CHECK(lamp == 0 && writes == 1); unsigned n = writes; run(100); CHECK(writes == n);
 CHECK(!ios6leo_check_led(3)); run(9); printf("check page, blink: %s\n", seen.c_str()); CHECK(seen == "G00G00G00"); leo_check_state c = {}; ios6leo_check_alerts(&c); CHECK(c.led == 4);
 run(3); CHECK(lamp == 0); n = writes; run(50); CHECK(writes == n); puts("three flashes in the 10 s, off afterwards, no more traffic OK");
 cable = 1; run(2); CHECK(lamp == 2); ios6leo_check_led(3); run(9); CHECK(seen == "G00G00G00"); run(3); CHECK(lamp == 2); ios6leo_alerts_full(true); run(1); CHECK(lamp == 1); ios6leo_check_led(3); run(4); ios6leo_check_led(0); run(1); CHECK(lamp == 1); puts("charging and full come back OK");
 for (int stop = 1; stop < 7; stop++) { ios6leo_check_led(3); run(stop); ios6leo_check_led(0); run(1); CHECK(lamp == 1); } cable = 0; run(2); CHECK(lamp == 0);
 dark = true; run(5); ledTold = true; run(3); run(20); printf("notification: %s\n", seen.c_str()); CHECK(seen.find("G0000G0000G") != std::string::npos); n = writes; run(3600); printf("writes in an hour: %u\n", writes - n); CHECK(writes - n <= 1441);
 for (int stop = 0; stop < 5; stop++) { dark = false; run(1); CHECK(lamp == 0); dark = true; ledTold = true; run(3 + stop); } dark = false; run(1); CHECK(lamp == 0); puts("the screen comes on: off within a second OK");
 finger = true; ios6leo_check_led(3); run(4); CHECK(seen == "0000"); finger = false; run(4); CHECK(seen == "G00G"); run(10); CHECK(lamp == 0); puts("a finger: the flash waits for it OK");
 run(3); CHECK(say(3).find("want=") != std::string::npos); run(1); CHECK(lamp == 1); finger = true; run(3); finger = false; run(1); CHECK(lamp == 0); run(40); puts("a finger while lit: off right after OK");
 broken = 2; ios6leo_check_led(3); run(5); CHECK(seen == "00G00"); run(10); CHECK(lamp == 0); puts("two bus errors: tried again each second OK");
 broken = 1000000; n = ledErrors; say(3); run(120); CHECK(ledErrors - n <= 9); broken = 0; say(254); run(61); CHECK(lamp == 0 && ledApplied == LED_OFF); puts("dead bus: three tries a minute, then right again OK");
 CHECK(say(4).size()); run(2); CHECK(lamp == 3 && say(255).find("shown=chip ") != std::string::npos); say(5); run(2); CHECK(lamp == 4); say(3); run(3); CHECK(seen == "G00"); say(254); run(1); CHECK(lamp == 0);
 say(4); run(35); CHECK(lamp == 0); puts("led chip, led fast: 0x51 {0,3} and {0,4}, 30 s, then automatic OK");
 puts("LED TESTS OK"); return 0;
}
