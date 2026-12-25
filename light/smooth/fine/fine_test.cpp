// PC test of leo_panel_gain.h and IOS6LeoFine.h against invented registers and an invented lamp chip. It proves the order of the
// writes and that everything is put back, not that the phone's display unit has these registers.
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
typedef int boolean_t;
#define FALSE 0
static int irq = 1, leo_fatal_active, leo_graphics_faulted, leo_graphics_owner = 1; static uintptr_t leo_mdp = 1;
static int ml_set_interrupts_enabled(int on) { int was = irq; irq = on; return was; }
static std::map<uint32_t, uint32_t> reg; static std::vector<uint32_t> written; static uint32_t broken;
static uint32_t leo_read(uint32_t o) { CHECK(!irq); return reg[o]; }
static void leo_write(uint32_t o, uint32_t v)
{ CHECK(!irq && (o == 0x90070 || (o >= 0x93400 && o <= 0x93694))); written.push_back(o); if (o != broken) reg[o] = v; }
static void leo_sync() {}
extern "C" {
#include "leo_panel_gain.h"
}

typedef uint32_t UInt32; typedef int wait_result_t; typedef void *thread_t;
#define THREAD_NULL 0
#define KERN_SUCCESS 0
#include "IOS6LeoPowerObservation.h"
#include "IOS6LeoBacklightProtocol.h"
static std::string said; static unsigned ms, lampFails; static int fineArg = 1; static LeoPowerObservation screen; static std::vector<int> lamp;
static unsigned lowest = 0x200, offAt = ~0u;
static void usb_printf(const char *f, ...) { char t[300]; va_list a; va_start(a, f); vsnprintf(t, sizeof t, f, a); va_end(a); said += t; }
#define bzero(p, n) memset(p, 0, n)
static void IOSleep(unsigned n) { ms += n; if (reg[0x90070] == 8 && reg[0x93400] < lowest) lowest = reg[0x93400]; if (ms >= offAt) screen.applied_level = 0; }
void ios6leo_backlight_observe(LeoPowerObservation *o) { *o = screen; }
extern "C" int ios6leo_hardware_lamp_byte(uint8_t v) { if (lampFails) { --lampFails; return -4; } lamp.push_back(v); return 0; }
static void PE_parse_boot_argn(const char *, int *v, size_t) { *v = fineArg; }
static int kernel_thread_start_priority(void (*f)(void *, int), void *a, int, thread_t *) { f(a, 0); return 0; }
static void thread_deallocate(thread_t) {}
static void thread_terminate_self() {}
static unsigned parse_number(const char **t) { while (**t == ' ') ++*t; return (unsigned)strtoul(*t, (char **)t, 0); }
static bool word(const char *l, const char *n, const char **r) { size_t k = strlen(n); if (strncmp(l, n, k) || (l[k] && l[k] != ' ')) return false; *r = l + k; return true; }
#include "IOS6LeoFine.h"

static std::string say(const char *c) { said.clear(); ms = 0; lamp.clear(); written.clear(); fine_command(c); CHECK(irq && !fineBusy); return said; }
static bool has(const char *t) { return said.find(t) != std::string::npos; }
int main()
{
 for (unsigned i = 0; i < 28; i++) reg[leo_gain_offset(i)] = i ? 0x1000 + i : 0;
 const auto before = reg;
 screen.version = screen.available = 1; screen.applied_level = 512;
 say(""); CHECK(written.empty() && lamp.empty()); printf("%s", said.c_str());
 fineArg = 0; for (const char *c : {"lamp", "gain 80", "fade"}) { say(c); CHECK(written.empty() && lamp.empty() && has("leo_fine=1")); } fineArg = 1;
 for (const char *c : {"gain 49", "gain 101", "gain", "gain 0", "x"}) { say(c); CHECK(written.empty() && has("usage")); }
 puts("only reads without leo_fine=1, wrong numbers refused OK");

 say("gain 75"); CHECK(has("result=0, off again=0") && ms == 3000 && lowest == 0x180 && reg == before);
 CHECK(written[27] == 0x90070 && written[28] == 0x90070);   // on after all words, off before the words get their old values
 lowest = 0x200; say("fade"); CHECK(lowest == (0x200 * 60 + 50) / 100 && reg == before); printf("gain and fade (%u ms) put everything back OK\n", ms);
 for (unsigned i = 0; i < 28; i++) { broken = leo_gain_offset(i); say("gain 75"); CHECK(ms == 0 && has("result=-4") && reg == before); } broken = 0;
 puts("a register that does not stay: off at once, no wait OK");
 reg[0x90070] = 1; say("gain 75"); CHECK(has("result=-3") && written.empty()); reg = before;
 leo_graphics_owner = 0; say("gain 75"); CHECK(has("result=-1") && written.empty()); leo_graphics_owner = 1;
 uint32_t w[28]; CHECK(!ios6leo_panel_gain(80, w) && w[1] == (0x200 * 80 + 50) / 100 && w[2] == 0 && w[5] == w[1] && w[9] == w[1] && w[17] == 255 && w[0] == 8);
 leo_graphics_faulted = 1; CHECK(!ios6leo_panel_gain(0, 0) && reg == before); leo_graphics_faulted = 0; puts("off works also after a picture fault OK");

 say("lamp"); CHECK(lamp.size() == 10 && lamp.back() == 0x60 && ms == 9 * 1400);
 offAt = 5000; say("lamp"); CHECK(lamp.size() < 6 && has("screen is off")); offAt = ~0u; screen.applied_level = 1024;
 lampFails = 1; say("lamp"); CHECK(lamp.size() == 1 && lamp[0] == 0x90);
 lampFails = 4; say("lamp"); CHECK(lamp.size() == 1 && lamp[0] == 0x90); puts("lamp test puts the level back, also after refusals, and leaves a dark screen dark OK");
 puts("FINE TESTS OK");
}
