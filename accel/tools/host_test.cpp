// PC test: the real IOS6LeoAccel.h on a virtual clock, against a model of the microP commands and the BMA150.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
typedef int IOReturn; typedef uint32_t UInt32;
#define kIOReturnSuccess 0
#define kIOReturnUnsupported 1
#define IOLog(...) ((void)0)
#define bzero(p, n) memset(p, 0, n)
#define OSMemoryBarrier() ((void)0)
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
static uint64_t T = 5000000000ULL; static uint64_t mach_absolute_time() { return T; }
struct IOLock { int n; }; static IOLock *IOLockAlloc() { return new IOLock(); }
static void IOLockLock(IOLock *l) { CHECK(!l->n); l->n = 1; } static void IOLockUnlock(IOLock *l) { l->n = 0; }
struct OSObject { virtual ~OSObject() {} void retain() {} void release() {} };
#define OSDynamicCast(t, x) dynamic_cast<t *>(x)
#define OSDeclareDefaultStructors(x)
#define OSDefineMetaClassAndStructors(x, y)
struct OSNumber : OSObject { uint32_t v; static OSNumber *withNumber(unsigned long long x, int) { OSNumber *n = new OSNumber; n->v = x; return n; } uint32_t unsigned32BitValue() { return v; } };
struct OSString : OSObject { static OSString *withCString(const char *) { return new OSString; } };
struct OSDictionary : OSObject { std::map<std::string, OSObject *> m; static OSDictionary *withCapacity(int) { return new OSDictionary; } void setObject(const char *k, OSObject *o) { m[k] = o; } OSObject *getObject(const char *k) { return m.count(k) ? m[k] : 0; } };
struct OSArray : OSObject { static OSArray *withCapacity(int) { return new OSArray; } bool setObject(OSObject *) { return true; } };
struct IOMemoryDescriptor {};
struct IOTimerEventSource;
struct IOWorkLoop : OSObject { static IOWorkLoop *workLoop() { return new IOWorkLoop; } int addEventSource(IOTimerEventSource *) { return 0; } };
static int registered;
struct IOService : OSObject { std::map<std::string, uint64_t> p; void setName(const char *) {} void setProperty(const char *, OSObject *) {} void setProperty(const char *, const char *) {} void setProperty(const char *, bool) {}
 void setProperty(const char *k, unsigned long long v, int) { p[k] = v; } void setProperty(const char *k, int v, int) { p[k] = v; } void setProperty(const char *k, uint32_t v, int) { p[k] = v; }
 virtual bool start(IOService *) { return true; } bool attach(IOService *) { return true; } void detach(IOService *) {} void registerService() { ++registered; } uint64_t getRegistryEntryID() { return 77; } virtual IOReturn setProperties(OSObject *) { return 0; } };
struct IOTimerEventSource : OSObject { OSObject *o; void (*f)(OSObject *, IOTimerEventSource *); uint64_t at; static std::vector<IOTimerEventSource *> all;
 static IOTimerEventSource *timerEventSource(OSObject *o, void (*f)(OSObject *, IOTimerEventSource *)) { IOTimerEventSource *t = new IOTimerEventSource; t->o = o; t->f = f; t->at = 0; all.push_back(t); return t; }
 int setTimeoutMS(uint32_t ms) { CHECK(ms); at = T + ms * 1000000ULL; return 0; } };
std::vector<IOTimerEventSource *> IOTimerEventSource::all;
struct Packet { uint8_t b[60]; }; static std::vector<Packet> packets;
struct IOS7LeoHIDQueue { bool initWithCapacity(int) { return true; } IOMemoryDescriptor *getMemoryDescriptor() { return new IOMemoryDescriptor; } bool enqueue(void *d, unsigned n) { CHECK(n == 60); Packet p; memcpy(p.b, d, 60); packets.push_back(p); return true; } };
struct LeoTouchState { unsigned ready, last_contacts, releases; };
enum { LEO_TOUCH_OK = 0, LEO_TOUCH_NOT_READY = -7, LEO_TOUCH_ARGUMENT = -1, LEO_TOUCH_BUS_ERROR = -4, LEO_TOUCH_PROTOCOL = -5 };
class IOS6LeoAccelService;
class IOHIDEventService : public IOService { public: IOMemoryDescriptor *queueMemory; IOLock *lock; IOWorkLoop *loop; IOTimerEventSource *timer; IOS7LeoHIDQueue *queue; LeoTouchState state; bool opened, previousDown, buttons;
 static uint64_t nowNanoseconds(void *) { return T; } virtual bool init(OSDictionary * = 0) { opened = previousDown = false; memset(&state, 0, sizeof(state)); return true; } };
static IOHIDEventService *leoAuxBusOwner;
static std::map<std::string, uint32_t> args;
static bool PE_parse_boot_argn(const char *n, void *o, int) { if (!args.count(n)) return false; *(uint32_t *)o = args[n]; return true; }
static bool dark; extern "C" int ios6leo_display_is_dark(void) { return dark; }

// ---- microP + BMA150 ----
static struct { uint8_t reg[256]; bool spi; uint8_t selected; int16_t pose[3], latched[3]; } chip;
static unsigned transfers, writes0a; static uint64_t lastTransfer; static int failing;
static int gate() { if (!leoAuxBusOwner->state.ready || leoAuxBusOwner->state.last_contacts) return LEO_TOUCH_NOT_READY; CHECK(leoAuxBusOwner->lock->n == 1); if (T - lastTransfer < 1500000) return LEO_TOUCH_NOT_READY; ++transfers; lastTransfer = T; T += 300000; return failing ? (--failing, LEO_TOUCH_BUS_ERROR) : 0; }
static int leo_touch_gsensor_write(LeoTouchState *, uint32_t c, const uint8_t *d, uint32_t n) {
 int r = gate(); if (r) return r; CHECK(!leoAuxBusOwner->previousDown);
 if (c == 0x21) { CHECK(n == 1); chip.spi = d[0]; return 0; }
 CHECK(chip.spi);
 if (c == 0x74) chip.selected = d[0]; else if (c == 0x73) { CHECK(n == 2); if (d[0] == 0x0a) { CHECK(!(d[1] & 0x7e)); ++writes0a; } if (d[0] == 0x14) CHECK((d[1] & 0xe0) == (chip.reg[0x14] & 0xe0)); chip.reg[d[0]] = d[1]; }
 else if (c == 0x76) for (int i = 0; i < 3; i++) chip.latched[i] = chip.reg[0x0a] & 1 ? 0 : chip.pose[i]; else CHECK(0);
 return 0; }
static int leo_touch_gsensor_read(LeoTouchState *, uint32_t c, uint8_t *d, uint32_t n) {
 int r = gate(); if (r) return r; CHECK(n == 2 && chip.spi);
 if (c == 0x75) { d[0] = chip.selected; d[1] = chip.reg[chip.selected]; } else { CHECK(c >= 0x77 && c <= 0x79); uint16_t v = (uint16_t)(chip.latched[c - 0x77] << 6); d[0] = v >> 8; d[1] = v & 0xff; }
 return 0; }
#include "IOS6LeoAccel.h"

static void run(double ms) { uint64_t end = T + (uint64_t)(ms * 1e6); for (;;) { IOTimerEventSource *n = 0; for (IOTimerEventSource *t : IOTimerEventSource::all) if (t->at && (!n || t->at < n->at)) n = t; if (!n || n->at > end) break; if (n->at > T) T = n->at; n->at = 0; n->f(n->o, n); } if (T < end) T = end; }
static OSDictionary *interval(uint32_t us) { OSDictionary *d = new OSDictionary; d->m["ReportInterval"] = OSNumber::withNumber(us, 32); return d; }
static int32_t word(const Packet &p, int at) { int32_t v; memcpy(&v, p.b + at, 4); return v; }
static void setup() { leoAuxBusOwner = new IOHIDEventService; leoAuxBusOwner->init(); leoAuxBusOwner->lock = IOLockAlloc(); leoAuxBusOwner->state.ready = 1; memset(&chip, 0, sizeof(chip)); chip.reg[0x0a] = 1; chip.reg[0x14] = 0xa9; chip.reg[0x15] = 0x80; chip.pose[2] = 256; }

int main(int argc, char **) {
 IOService platform; char text[512]; setup();
 if (argc > 1) {                                                            // no boot argument: only the command
  ios6leo_register_accel(&platform); run(5000); CHECK(!transfers && !registered && !accelService);
  ios6leo_accel_command(false, text, 512); printf("%s", text); CHECK(!accelService && !transfers);
  chip.pose[0] = 3; chip.pose[1] = 250; chip.pose[2] = -12;
  ios6leo_accel_command(true, text, 512); run(1000); ios6leo_accel_command(false, text, 512); printf("%s", text);
  CHECK(!registered && !ios6leo_accel_published && packets.empty() && strstr(text, "raw x=3 y=250 z=-12") && strstr(text, "upright"));
  run(30000); unsigned n = transfers; CHECK(chip.reg[0x0a] == 1 && !chip.spi); run(60000); CHECK(transfers == n);
  puts("accel read without leo_accel=1: values, nothing for iOS, asleep again after 30 s OK"); return 0; }
 args["leo_accel"] = 1; ios6leo_register_accel(&platform); IOS6LeoAccelService *s = accelService; CHECK(s && registered == 1 && ios6leo_accel_published);
 run(10000); CHECK(!transfers); puts("no traffic until iOS asks OK");
 s->opened = true; s->setProperties(interval(100000)); run(3000);
 CHECK(packets.size() >= 25 && packets.size() <= 31 && chip.reg[0x0a] == 0 && chip.reg[0x14] == 0xa0 && chip.reg[0x15] == 0x88);
 printf("100 ms asked: %u samples in 3 s, %u transfers\n", (unsigned)packets.size(), transfers);
 const Packet &p = packets.back(); CHECK(word(p, 12) == 1 && word(p, 16) == 44 && word(p, 20) == 13 && word(p, 48) == 0 && word(p, 52) == 0 && word(p, 56) == -65536);
 puts("flat on the table: ios z = -1.0 g OK");
 static const struct { int16_t r[3]; int x, y, z; } pose[] = {{{0, 256, 0}, 0, -65536, 0}, {{0, -256, 0}, 0, 65536, 0}, {{256, 0, 0}, -65536, 0, 0}, {{-512, 0, 511}, 131072, 0, -130816}};
 for (auto &q : pose) { memcpy(chip.pose, q.r, 6); run(300); const Packet &k = packets.back(); CHECK(word(k, 48) == q.x && word(k, 52) == q.y && word(k, 56) == q.z); }
 puts("axes, signs and both ends of the range OK");
 s->setProperties(interval(1000)); size_t a = packets.size(); run(3000); printf("1 ms asked: %u samples a second\n", (unsigned)(packets.size() - a) / 3); CHECK(packets.size() - a <= 92);
 leoAuxBusOwner->previousDown = true; leoAuxBusOwner->state.last_contacts = 1; unsigned n = transfers; run(5000); CHECK(transfers == n);
 leoAuxBusOwner->previousDown = false; leoAuxBusOwner->state.last_contacts = 0; leoAuxBusOwner->state.releases++; run(140); CHECK(transfers == n); run(500); CHECK(transfers > n); puts("finger down: no traffic, and 150 ms after OK");
 dark = true; run(600); n = transfers; CHECK(chip.reg[0x0a] == 1 && !chip.spi); run(60000); CHECK(transfers == n); dark = false; a = packets.size(); run(1500); CHECK(packets.size() > a + 20); puts("screen off: sensor asleep, no traffic; back when lit OK");
 s->setProperties(interval(0)); run(500); n = transfers; CHECK(chip.reg[0x0a] == 1 && !chip.spi); run(60000); CHECK(transfers == n); puts("nobody asks: asleep OK");
 s->setProperties(interval(50000)); run(1000); failing = 2; a = packets.size(); run(4000); CHECK(packets.size() > a && !strstr((s->command(false, text, 512), text), "stopped=1")); puts("two bus errors: recovers OK");
 failing = 1000; run(120000); s->command(false, text, 512); CHECK(strstr(text, "stopped=1")); n = transfers; run(60000); CHECK(transfers == n); printf("%spersistent errors: stops for this boot OK\nwrites to the control register: %u, never a command bit\nALL OK\n", text, writes0a);
 return 0;
}
