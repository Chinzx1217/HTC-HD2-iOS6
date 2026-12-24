// PC test: the real tick/poll/commit code of IOS7LeoHIDTouch.cpp (cut out by check.py, before and after apply.py),
// the real leo_touch_transport.c and the real queue on a virtual clock, against a model of the panel, the bus and backboardd.
//   touch_test stream FILE key=value...   replay recorded reports ("T ms raw9" lines), print every queue entry and timer
//   touch_test all                        made-up fingers (needs the patched code)
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <string>
#include <vector>
typedef uint32_t UInt32; typedef int IOReturn; typedef uint64_t AbsoluteTime;
#define kIOReturnSuccess 0
#define IOLog(...) ((void)0)
#define OSMemoryBarrier() ((void)0)
#define MACH_PORT_NULL 0
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
#ifndef bzero
#define bzero(p, n) memset(p, 0, n)
#endif
#ifndef bcopy
#define bcopy(a, b, n) memcpy(b, a, n)
#endif
#ifndef __packed
#endif
#define LEO_TOUCH_DELIVER 1
static uint64_t T = 5000000000ULL; static uint64_t mach_absolute_time() { return T; }
static void(absolutetime_to_nanoseconds)(uint64_t a, uint64_t *b) { *b = a; } static void(nanoseconds_to_absolutetime)(uint64_t a, uint64_t *b) { *b = a; }
struct IOLock { int n; }; static void IOLockLock(IOLock *l) { CHECK(!l->n); l->n = 1; } static void IOLockUnlock(IOLock *l) { CHECK(l->n); l->n = 0; }
static std::map<std::string, uint32_t> args;
static bool PE_parse_boot_argn(const char *n, void *o, int) { if (!args.count(n)) return false; *(uint32_t *)o = args[n]; return true; }
static bool dark; extern "C" int ios6leo_display_is_dark(void) { return dark; }
#include "leo_touch_transport.c"
#include "IOS7LeoTouchWire.h"
#include "IOS7LeoTouchQueue.h"
#include "leo_touch_tap.h"
#ifdef PATCHED
#include "leo_touch_multi.h"
#include "IOS6LeoTouchTimes.h"
#endif
static bool printing; static std::vector<std::vector<uint8_t> > sent; static std::vector<uint64_t> sentAt, timers;

// ---- panel and bus: a report waits (line low) every 10 ms while touched, once more at the lift ----
struct Report { uint64_t at; uint8_t raw[9]; };
static struct Panel { std::vector<Report> script; size_t next; uint8_t now[9]; bool waiting; unsigned pos; bool active; unsigned reads; uint64_t readyAt; std::vector<double> wait;
 void step() { while (next < script.size() && script[next].at <= T) { memcpy(now, script[next].raw, 9); waiting = true; readyAt = script[next].at; ++next; } } } panel;
struct OSObject { virtual ~OSObject() {} };
#define OSDynamicCast(t, x) dynamic_cast<t *>(x)
struct IOTimerEventSource { uint64_t at; int setTimeoutMS(uint32_t ms) { CHECK(ms); at = T + ms * 1000000ULL; timers.push_back(at); return 0; } int wakeAtTime(AbsoluteTime t) { at = t; timers.push_back(at); return 0; } };
static bool stalled;
struct IOS7LeoHIDQueue { uint32_t head, tail, writer; uint8_t bytes[4096]; bool failing;
 static void none(void *) {} uint32_t readerHead() { return head; } uint32_t writerTail() { return writer; }
 bool enqueue(void *d, uint32_t n) {
  if (!leo_touch_queue_enqueue<uint32_t>(&head, &tail, bytes, &writer, d, n, none, none, 0)) return false;
  sent.push_back(std::vector<uint8_t>((uint8_t *)d, (uint8_t *)d + n)); sentAt.push_back(T); if (!panel.wait.empty() || panel.readyAt) panel.wait.push_back((T - panel.readyAt) / 1e6);
  if (printing) { printf("%llu %u ", (unsigned long long)T, (unsigned)n); for (uint32_t i = 0; i < n; i++) printf("%02x", ((uint8_t *)d)[i]); puts(""); } return true; }
 void discardAll() { head = tail = writer = 0; } };
class IOHIDEventService : public OSObject { public: IOLock *lock; IOTimerEventSource *timer; IOS7LeoHIDQueue *queue; LeoTouchState state; LeoHIDPacket pendingPacket, lastPacket;
 bool opened, pending, previousDown, lastValid, buttons, buttonLastValid; int buttonFIFO;
 unsigned packetLogs, eventLogs, queueErrors, transferLogs, readerProgress, readerLogs, observedHead, enqueued, downEvents, moveEvents, upEvents, queueFailures;
 static uint32_t readRegister(void *, uint32_t region, uint32_t off) { panel.step(); if (region == 2) return off == 0x858 ? (panel.waiting ? 0U : 1U << 24) : 0; if (region) return 0;
  if (off == 8) { T += 1000; return panel.active ? 0x1b02 : 0; } if (off == 12) { T += 95000; uint8_t v = panel.now[panel.pos++]; if (panel.pos == 9) { panel.active = false; panel.waiting = false; ++panel.reads; } return v; } return 0; }
 static void writeRegister(void *, uint32_t region, uint32_t off, uint32_t v) { if (!region && !off && (v & 0x100)) { panel.active = true; panel.pos = 0; T += 95000; } }
 static uint64_t nowNanoseconds(void *) { return T; } static int delayUs(void *, uint32_t us) { T += us * 1000ULL; return 1; }
 uint64_t getRegistryEntryID() { return 77; } void publishSnapshot() {} void pollButtons() {}
 static void tick(OSObject *, IOTimerEventSource *); void poll(void); void commitPacket(void); void closeReader(void);
#ifdef PATCHED
 bool sendFrame(void); void pollFrame(const LeoTouchReport &, uint32_t); bool watch(IOTimerEventSource *);
#endif
};
static void leo_touch_inc(unsigned *v) { ++*v; } static volatile unsigned leoInputCount;
#include "cut.inc"

static IOHIDEventService *S; static IOTimerEventSource *C;
static void setup(const std::map<std::string, uint32_t> &a) {
 args = a; dark = stalled = false; T = 5000000000ULL; sent.clear(); sentAt.clear(); timers.clear(); panel = Panel(); panel.now[0] = 0x5a;
 leoTouchFast = -1; leoTouchFastDeadline = 0; memset(leoTouchStats, 0, sizeof(leoTouchStats)); leoTouchTap = LeoTouchTap();
#ifdef PATCHED
 leoTouchMulti = leoTouchWatch = -1; leoTouchReadAt = leoTouchFullAt = 0; memset(&leoTouchTracker, 0, sizeof(leoTouchTracker)); memset(&leoTouchTimes, 0, sizeof(leoTouchTimes));
#endif
 S = new IOHIDEventService(); S->lock = new IOLock(); S->timer = C = new IOTimerEventSource(); S->queue = new IOS7LeoHIDQueue();
 memset(&S->state, 0, sizeof(S->state)); S->state.ready = 1; LeoTouchIO io = {S, S->readRegister, S->writeRegister, S->nowNanoseconds, S->delayUs, 4096, 0}; S->state.io = io;
 S->opened = true; S->pending = S->previousDown = S->lastValid = S->buttons = S->buttonLastValid = false; S->packetLogs = S->eventLogs = S->queueErrors = S->transferLogs = 99; S->readerProgress = S->readerLogs = S->observedHead = 0;
 S->enqueued = S->downEvents = S->moveEvents = S->upEvents = S->queueFailures = 0; C->at = T + 20000000; }
static void run(double ms) { uint64_t end = T + (uint64_t)(ms * 1e6); while (C->at <= end) { if (C->at > T) T = C->at; T += 30000; if (!stalled) S->queue->head = S->queue->writer; S->tick(S, C); } if (T < end) T = end; }

#ifdef PATCHED
// ---- what backboardd and UIKit do with a packet (sub_cf08 of the 6.1.6 backboardd, __UIApplicationHandleEvent) ----
static struct Phone { bool tracking; std::map<int, std::pair<int, int> > touch; std::string log; int types[9]; int lastX[3], lastY[3];
 void take(const std::vector<uint8_t> &b) {
  LeoHIDHeader h; memcpy(&h, &b[0], 16); CHECK(b.size() == 16 + 104 * h.eventCount && h.eventCount >= 2 && h.eventCount <= 3); std::vector<LeoHIDDigitizer> d(h.eventCount); memcpy(&d[0], &b[16], 104 * h.eventCount);
  CHECK(d[0].depth == 0 && d[0].transducerType == 3 && (d[0].options & 2)); int touching = 0; bool change = false; unsigned mask = 0; char s[60];
  for (size_t i = 1; i < d.size(); i++) { CHECK(d[i].size == 104 && d[i].type == 11 && d[i].depth == 1 && d[i].index >= 1 && d[i].index <= 2 && d[i].index == d[i].identity && d[i].transducerType == 0x22); if (i == 2) CHECK(d[1].index != d[2].index); bool on = d[i].options & 0x20000; touching += on; change |= (d[i].eventMask & 2) != 0; mask |= d[i].eventMask; CHECK(!on == !(d[i].options & 0x10000)); }
  CHECK(mask == d[0].eventMask && (touching > 0) == ((d[0].options & 0x20000) != 0));
  int type = tracking && touching && change ? 5 : !tracking && touching ? 1 : !touching && tracking ? 6 : tracking && !(mask & 3) && (mask & 4) ? 2 : 0; CHECK(type); ++types[type]; tracking = touching > 0;
  for (size_t i = 1; i < d.size(); i++) { int k = d[i].index; bool on = d[i].options & 0x20000, had = touch.count(k); int x = (int)((d[i].x * 479LL + 32768) >> 16), y = (int)((d[i].y * 799LL + 32768) >> 16); CHECK(on || had);
   CHECK(((d[i].eventMask & 2) != 0) == (on != had)); if (on != had) { sprintf(s, "%c%d ", on ? '+' : '-', k); log += s; } if (on) touch[k] = std::make_pair(x, y); else touch.erase(k); lastX[k] = x; lastY[k] = y; }
  CHECK((int)touch.size() == touching); } } phone;
static size_t taken; static void feed() { for (; taken < sent.size(); taken++) phone.take(sent[taken]); }
static void start(std::map<std::string, uint32_t> a) { setup(a); phone = Phone(); taken = 0; }

// ---- fingers -> raw reports the way the panel does it ----
struct P { double x, y; }; static int SHARE = 80;
static void put(uint8_t *b, double x, double y) { int rx = (int)(6 + x * 570 / 479 + .5), ry = (int)(6 + y * 946 / 799 + .5); b[0] = (rx >> 8) << 4 | ry >> 8; b[1] = rx; b[2] = ry; }
enum { SWAP = 1, ROWS = 2 };
static Report report(double ms, const std::vector<P> &f, int how = 0) {
 Report r; r.at = 5000000000ULL + (uint64_t)(ms * 1e6); memset(r.raw, 0, 9); r.raw[0] = 0x5a; r.raw[8] = 1 | f.size() << 1; if (f.empty()) return r;
 P a = f[0], b = f.back(); if (f.size() == 2) { if (fabs(a.x - b.x) < SHARE) a.x = b.x = (a.x + b.x) / 2; if (fabs(a.y - b.y) < SHARE) a.y = b.y = (a.y + b.y) / 2; if (how & ROWS) std::swap(a.y, b.y); if (how & SWAP) std::swap(a, b); }
 put(r.raw + 1, a.x, a.y); put(r.raw + 4, b.x, b.y); return r; }
static std::map<std::string, uint32_t> A(int multi, int watch = 0) { std::map<std::string, uint32_t> a; a["leo_touch_fast"] = 1; a["leo_touch_tap"] = 1; if (multi) a["leo_touch_multi"] = multi; if (watch) a["leo_touch_watch"] = watch; return a; }
static double off(int k, P p) { if (!phone.touch.count(k)) return 1e9; return hypot(phone.touch[k].first - p.x, phone.touch[k].second - p.y); }

static void orders() { // land and lift in every order
 for (int first = 0; first < 2; first++) for (int how = 0; how < 2; how++) {
  start(A(1)); P a = {100, 200}, b = {380, 600}; double t = 100; std::vector<P> one(1, a), two; two.push_back(a); two.push_back(b);
  for (; t < 300; t += 10) panel.script.push_back(report(t, one)); for (; t < 500; t += 10) panel.script.push_back(report(t, two, how));
  for (; t < 700; t += 10) panel.script.push_back(report(t, std::vector<P>(1, first ? b : a))); for (int k = 0; k < 2; k++, t += 10) panel.script.push_back(report(t, std::vector<P>()));
  run(480); feed(); CHECK(off(1, a) < 3 && off(2, b) < 3); run(200); feed(); CHECK(phone.touch.size() == 1 && off(first ? 2 : 1, first ? b : a) < 3); run(200); feed();
  CHECK(phone.log == (first ? "+1 +2 -1 -2 " : "+1 +2 -2 -1 ") && phone.types[1] == 1 && phone.types[5] == 2 && phone.types[6] == 1 && !S->previousDown);
  // first finger lifted, a third landing takes the free place
  if (first) { start(A(1)); t = 100; for (; t < 200; t += 10) panel.script.push_back(report(t, one)); for (; t < 300; t += 10) panel.script.push_back(report(t, two, how)); for (; t < 400; t += 10) panel.script.push_back(report(t, std::vector<P>(1, b)));
   P c = {60, 100}; std::vector<P> again; again.push_back(b); again.push_back(c); for (; t < 500; t += 10) panel.script.push_back(report(t, again, how)); panel.script.push_back(report(t, std::vector<P>())); run(480); feed(); CHECK(off(1, c) < 3 && off(2, b) < 3); run(200); feed(); CHECK(phone.log == "+1 +2 -1 +1 -1 -2 "); } }
 // both land and lift in one report
 start(A(1)); P a = {100, 200}, b = {380, 600}; std::vector<P> two; two.push_back(a); two.push_back(b); for (double t = 100; t < 200; t += 10) panel.script.push_back(report(t, two)); panel.script.push_back(report(200, std::vector<P>())); run(500); feed();
 CHECK(phone.log == "+1 +2 -1 -2 " && phone.types[1] == 1 && phone.types[6] == 1 && phone.types[5] == 0); puts("landing and lifting in every order, same finger numbers: OK"); }

struct Result { double worst, spread; unsigned exchanged; };
// move two fingers along paths; the largest distance between a finger and its own touch while columns and rows are apart, and the pinch error
static Result travel(int mode, P (*path)(int, double), int how, bool together, uint32_t seed = 0) {
 start(A(mode)); Result r = {0, 0, 0}; double t = 100; srand(seed);
 if (!together) for (; t < 200; t += 10) panel.script.push_back(report(t, std::vector<P>(1, path(0, 0)))); double begin = t; run(t - 5);
 for (; t < begin + 1000; t += 10) { std::vector<P> f; f.push_back(path(0, (t - begin) / 1000)); f.push_back(path(1, (t - begin) / 1000)); int h = seed ? rand() & 3 : how; if (t == begin && together) h &= ~ROWS; panel.script.push_back(report(t, f, h)); run(10); feed();
  if (t > begin + 100) { bool swap = together && off(1, f[0]) > off(1, f[1]); (void)swap; if (fabs(f[0].x - f[1].x) >= SHARE + 15 && fabs(f[0].y - f[1].y) >= SHARE + 15) r.worst = fmax(r.worst, fmax(off(1, f[0]), off(2, f[1])));
   double real = hypot(f[0].x - f[1].x, f[0].y - f[1].y), seen = hypot(phone.touch[1].first - phone.touch[2].first, phone.touch[1].second - phone.touch[2].second); r.spread = fmax(r.spread, fabs(real - seen)); } }
 panel.script.push_back(report(t, std::vector<P>())); run(200); feed(); CHECK(phone.touch.empty() && phone.log == "+1 +2 -1 -2 "); r.exchanged = leoTouchTracker.exchanged; return r; }
static P pinchOut(int k, double t) { P c = {240, 400}, d = {60 + 130 * t, 70 + 200 * t}; P r = {c.x + (k ? d.x : -d.x), c.y + (k ? d.y : -d.y)}; return r; }
static P pinchIn(int k, double t) { return pinchOut(k, 1 - t); }
static P pinchFlat(int k, double t) { P r = {k ? 270.0 : 210.0, 400 + (k ? 1 : -1) * (80 + 250 * t)}; return r; }
static P turn(int k, double t) { double w = 0.7 + t * 1.75; P r = {240 + (k ? 1 : -1) * 170 * cos(w), 400 + (k ? 1 : -1) * 170 * sin(w)}; return r; }
static P scroll(int k, double t) { P r = {k ? 330.0 : 150.0, (k ? 560.0 : 700.0) - 500 * t}; return r; }

static void gestures() {
 struct { const char *name; P (*f)(int, double); } g[] = {{"pinch out", pinchOut}, {"pinch in", pinchIn}, {"pinch in one column", pinchFlat}, {"two-finger scroll", scroll}};
 for (auto &q : g) for (int how = 0; how < 4; how++) for (int together = 0; together < 2; together++) { if (together && (how & SWAP)) continue; if (together && (how & ROWS)) continue; Result r = travel(1, q.f, how, together); if (how == 0 && !together) printf("%s: finger error %.0f px, spread error %.0f px\n", q.name, r.worst, r.spread); CHECK(r.worst < 45); CHECK(r.spread < 90); }
 unsigned ex = 0; for (uint32_t seed = 1; seed <= 40; seed++) for (auto &q : g) { Result r = travel(1, q.f, 0, false, seed); ex += r.exchanged; CHECK(r.worst < 45); } CHECK(ex > 100);
 printf("points in random order with the rows exchanged at random (%u times put right): fingers kept OK\n", ex);
 Result a = travel(1, turn, 0, false), b = travel(3, turn, 0, false), c = travel(1, turn, ROWS, false), d = travel(3, turn, ROWS, false);
 printf("rotation through one column, largest finger error: correct pairs mode1 %.0f mode3 %.0f px; exchanged pairs mode1 %.0f mode3 %.0f px\n", a.worst, b.worst, c.worst, d.worst); CHECK(a.worst < 45 && b.worst < 45 && d.worst < 45); }

static void hold() { // a held button does not move when the second thumb lands in the same row (landscape: same column)
 for (int mode = 1; mode <= 5; mode += 4) { start(A(mode)); P a = {240, 80}, b = {290, 700}; double t = 100; std::vector<P> two; two.push_back(a); two.push_back(b); for (; t < 300; t += 10) panel.script.push_back(report(t, std::vector<P>(1, a))); for (; t < 500; t += 10) panel.script.push_back(report(t, two)); for (; t < 700; t += 10) panel.script.push_back(report(t, std::vector<P>(1, a))); panel.script.push_back(report(t, std::vector<P>()));
  run(480); feed(); printf("held button, second thumb in the same row, mode %d: first off by %.0f px, second by %.0f px\n", mode, off(1, a), off(2, b)); if (mode == 1) CHECK(off(1, a) < 3 && off(2, b) < 4); run(500); feed(); CHECK(phone.log == "+1 +2 -2 -1 "); } }

static void full() { // reader stalled: nothing lost, nothing out of order; then the reader closes and opens with fingers down
 start(A(1)); stalled = true; std::vector<P> two(2); double t = 100; for (; t < 900; t += 10) { two[0].x = 100; two[0].y = 100 + t / 3; two[1].x = 400; two[1].y = 700 - t / 3; panel.script.push_back(report(t, t < 200 ? std::vector<P>(1, two[0]) : two)); } panel.script.push_back(report(t, std::vector<P>()));
 run(700); CHECK(S->pending && S->queueFailures > 10); size_t before = sent.size(); stalled = false; run(500); CHECK(sent.size() > before + 5 && !S->pending); feed(); CHECK(phone.touch.empty() && phone.log == "+1 +2 -1 -2 ");
 start(A(1)); panel.script.clear(); for (t = 100; t < 900; t += 10) { two[0].y = t / 3; panel.script.push_back(report(t, two)); } panel.script.push_back(report(t, std::vector<P>())); run(300); feed(); IOLockLock(S->lock); S->closeReader(); IOLockUnlock(S->lock); size_t n = sent.size(); run(100); CHECK(sent.size() == n);
 S->opened = true; phone = Phone(); run(100); feed(); CHECK(phone.log == "+1 +2 " && phone.types[1] == 1); run(800); feed(); CHECK(phone.touch.empty()); puts("full queue and a reader that comes back: OK"); }

static void delays() {
 for (int watch = 0; watch <= 4; watch += 2) { start(A(1, watch)); srand(5); leoTouchTimes.on = 1; double t = 100; for (int g = 0; g < 60; g++) { t += 200 + rand() % 20000 / 1000.0; double y = 700; for (int i = 0; i < 30; i++, t += 10.7) { y -= 15; P p = {200, y}; panel.script.push_back(report(t, std::vector<P>(1, p))); } panel.script.push_back(report(t, std::vector<P>())); }
  run(t + 300); feed(); CHECK(phone.touch.empty() && phone.types[1] == 60); double sum = 0, top = 0; for (double w : panel.wait) { sum += w; top = fmax(top, w); } double least = 1e9; int c = 0; for (size_t i = 1; i < sentAt.size(); i++) { double d = (sentAt[i] - sentAt[i - 1]) / 1e6; if (d < least) least = d; ++c; }
  printf("model, panel report every 10.7 ms, watch=%d: report ready -> event average %.1f ms, most %.1f ms; events at least %.1f ms apart; %u timer runs, %u reads\n", watch, sum / panel.wait.size(), top, least, (unsigned)timers.size(), panel.reads); CHECK(least > 8.2);
  if (watch == 2) ios6leo_touch_command("delay", [](const char *s) { fputs(s, stdout); }); }
 start(A(1, 2)); dark = true; run(5000); CHECK(timers.size() < 100); puts("screen off: as slow as before OK"); }
#endif

int main(int argc, char **argv) {
 if (argc > 2 && !strcmp(argv[1], "stream")) { std::map<std::string, uint32_t> a; for (int i = 3; i < argc; i++) { char *e = strchr(argv[i], '='); *e = 0; a[argv[i]] = atoi(e + 1); }
  setup(a); printing = true; FILE *f = fopen(argv[2], "r"); CHECK(f); char line[100]; double end = 0; while (fgets(line, sizeof(line), f)) { double ms; char hex[40]; if (sscanf(line, "T %lf %18s", &ms, hex) != 2) continue; Report r; r.at = 5000000000ULL + (uint64_t)(ms * 1e6); for (int i = 0; i < 9; i++) { unsigned v; sscanf(hex + 2 * i, "%2x", &v); r.raw[i] = v; } panel.script.push_back(r); end = ms; } fclose(f);
  run(end + 500); for (uint64_t t : timers) printf("timer %llu\n", (unsigned long long)t); printf("counts %u %u %u %u\n", S->enqueued, S->downEvents, S->moveEvents, S->upEvents); return 0; }
#ifdef PATCHED
 orders(); hold(); gestures(); full(); delays(); puts("ALL OK");
#endif
 return 0; }
