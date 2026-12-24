// PC test of the capture beside playback: the real code from IOS6LeoAudio.cpp (capture.inc made by check.py) and the real mic_read() of the
// sound plug-in (mic_read.inc) against a DSP that only exists here. It proves order of calls, closing, errors and the sound path,
// not that the phone's DSP accepts any of it.
#include <cmath>
#include <cstdarg>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>
#define CHECK(x) do { if (!(x)) { printf("WRONG line %d: %s\n", __LINE__, #x); exit(1); } } while (0)
#define ALOG(...) ((void)0)
// ---- kernel names
typedef uint32_t IOOptionBits, IOByteCount; typedef void *thread_t; typedef int wait_result_t; typedef uintptr_t vm_offset_t; struct IOLock { int n; };
enum { kIODirectionInOut = 3, kIOMemoryPhysicallyContiguous = 16, kIOMapInhibitCache = 256, KERN_SUCCESS = 0 };
#define kIOMemoryMapperNone 0
static const uint64_t MS = 1000000ULL; static uint64_t clockNs = 1;
static uint64_t now_ns() { return clockNs; } static uint64_t mach_absolute_time() { return clockNs; }
static void fence() {} static void flush_dcache(vm_offset_t, unsigned, int) {}
static uint8_t dma[16384]; static bool noMemory;
struct IOBufferMemoryDescriptor { static IOBufferMemoryDescriptor *withOptions(IOOptionBits, unsigned, unsigned) { static IOBufferMemoryDescriptor d; return noMemory ? 0 : &d; }
 void *getBytesNoCopy() { return dma; } uint64_t getPhysicalSegment(unsigned at, IOByteCount *n, int) { *n = 4096; return 0x20000000 + at; } void release() {} };
static void round_(); static void IOSleep(unsigned ms) { for (unsigned i = 0; i < ms; i += 2) round_(); }
static void IOLockLock(IOLock *) {} static void IOLockUnlock(IOLock *) {} static void thread_deallocate(thread_t) {}
static uint32_t span_us(uint64_t a, uint64_t b, uint32_t *s) { uint64_t us = b > a ? (b - a) / 1000 : 0; if (s) *s = us / 1000000; return s ? us % 1000000 : us; }
static uint32_t span_ns_ms(uint64_t ns) { return ns / MS > 10000 ? 10000 : ns / MS; }
#include "IOS6LeoAudio.h"
#include "defines.inc"
struct LeoDal { int id; }; struct LeoSession { LeoDal dal; uint32_t session; volatile bool openDone; uint32_t openStatus; volatile uint32_t bufDone; };
static LeoSession sControl = {{1}, 1}, sStream = {{2}, 2}, sCapture = {{5}, 0}; static LeoDal dAdie = {4};
static uint32_t last[8]; static bool dspLost; static volatile uint32_t *engHeader; static IOBufferMemoryDescriptor *engShared; static IOLock *engineLock;
static uint32_t engState; static uint64_t engErrorAt; static int engError; static bool engAlive;
static void put32(uint8_t *p, uint32_t v) { memcpy(p, &v, 4); } static uint32_t get32(const uint8_t *p) { uint32_t v; memcpy(&v, p, 4); return v; }
// ---- the DSP
static std::vector<std::string> calls; static std::string failAt; static int failWith; static bool silentDsp, lose; static double realRate = 8000, tone = 440; static std::vector<uint32_t> queued; static uint64_t dueAt; static double phase; static uint32_t taken;
static int call(const char *format, ...) { char t[120]; va_list a; va_start(a, format); vsnprintf(t, sizeof(t), format, a); va_end(a); calls.push_back(t);
 if (!failAt.empty() && calls.back().compare(0, failAt.size(), failAt) == 0) { if (lose) { dspLost = true; clockNs += 2000 * MS; } return failWith; } return 0; }
static int clock_call(uint32_t c, uint32_t a, uint32_t b) { return call("clock %u %u %u", c, a, b); }
static void mic_bias(bool on, bool = true) { call("bias %d", on); }
static void acdb_update(uint32_t a, uint32_t b, uint32_t, uint32_t) { call("acdb %u %u", a, b); }
static int dal_f1(LeoDal *, uint32_t op, uint32_t a, uint32_t b) { return op == ADIE_OP_SET_PATH ? call("path %x %u", a, b) : op == ADIE_OP_SET_FREQ_PLAN ? call("plan %u %u", a, b) : call("stage %u %x", a, b); }
static int dal_f0(LeoDal *, uint32_t, uint32_t) { queued.clear(); return call("close"); }
static int audio_ioctl(LeoSession *s, uint32_t c, const uint32_t *in, uint32_t bytes) {
 if (c == IOCTL_SWITCH_PREPARE) { CHECK(bytes == 18 && in[2] == DEVICE_HANDSET_MIC && in[3] == DEVICE_HANDSET_MIC && in[4] == 0x100); return call("prepare"); }
 if (c == IOCTL_SET_DEVICE_MUTE) { CHECK(in[2] == DEVICE_HANDSET_MIC && in[3] == 1 && in[4] == 0); return call("unmute"); }
 return call(c == IOCTL_SWITCH_STANDBY ? "standby" : c == IOCTL_SWITCH_COMMIT ? "commit" : c == IOCTL_SESSION_START ? "start" : c == IOCTL_STREAM_STOP ? "stop" : "?"); }
static bool session_begin(LeoSession *s, uint32_t n) { s->session = n; s->openDone = false; s->openStatus = 0; s->bufDone = 0; return !call("attach %u", n); }
static void session_end(LeoSession *) { call("detach"); }
static int dal_f5(LeoDal *, uint32_t op, const uint32_t *in, uint32_t bytes) {
 if (op == AUDIO_OP_OPEN) { CHECK(bytes == 80 && in[2] == 1 && in[8] == 0x20 && in[9] == FORMAT_PCM && in[12] == 1024); int r = call("open %u", get32(dma + 4)); CHECK(dma[0] == 1 && dma[2] == 16 && dma[8] == 1 && dma[9] == 1); if (!r) sCapture.openDone = true; return r; }
 CHECK(op == AUDIO_OP_READ && bytes == 52 && in[3] == 1024 && in[2] >= 0x20001000 && in[2] + 1024 <= 0x20002000); for (uint32_t q : queued) CHECK(q != in[2]);
 int r = call("read"); if (calls.size() > 60) calls.pop_back(); if (r >= 0) { if (queued.empty()) dueAt = clockNs + (uint64_t)(512 / realRate * 1e9); queued.push_back(in[2]); } return r; }
static void service() { while (!silentDsp && !queued.empty() && clockNs >= dueAt) { uint8_t *p = dma + (queued[0] - 0x20000000); for (int i = 0; i < 512; i++) { int16_t v = (int16_t)lround(8000 * sin(phase)); memcpy(p + 2 * i, &v, 2); phase += 2 * M_PI * tone / realRate; }
  queued.erase(queued.begin()); sCapture.bufDone++; taken++; dueAt += (uint64_t)(512 / realRate * 1e9); } }
static int kernel_thread_start_priority(void (*)(void *, wait_result_t), void *, int, thread_t *) { call("engine"); engAlive = true; engState = LEO_AUDIO_STATE_RUNNING; return 0; }
enum { ENG_PRIORITY = 81 };
#include "capture.inc"
static void eng_thread(void *, wait_result_t) {}
static void round_() { clockNs += 2 * MS; service(); if (engAlive) cap_step(); }
// ---- the plug-in
static struct { volatile uint32_t *shm; uint32_t quiet, parked, micPos; int micFlow; } g; static void engine_call(uint32_t, const uint64_t *, uint32_t) { call("plug-in start"); }
#include "mic_read.inc"
static std::vector<uint32_t> shared((LEO_AUDIO_SHM_BYTES + LEO_AUDIO_MIC_FRAMES * 2) / 4);
static void fresh(uint32_t mode) { micMode = mode; micRate = mode == 16000 ? 16000 : 8000; std::fill(shared.begin(), shared.end(), 0); engHeader = g.shm = shared.data(); static IOBufferMemoryDescriptor d; engShared = &d; if (mode > 1) { engHeader[LEO_AUDIO_SHM_MIC_FRAMES] = LEO_AUDIO_MIC_FRAMES; engHeader[LEO_AUDIO_SHM_MIC_OFFSET] = LEO_AUDIO_SHM_BYTES; }
 capStep = 0; capSeen = 0; capError = 0; capReadAt = 0; capDead = capTest = dspLost = lose = silentDsp = noMemory = false; failAt = ""; calls.clear(); queued.clear(); engAlive = true; engState = LEO_AUDIO_STATE_RUNNING; g.quiet = g.parked = 0; g.micFlow = 0; realRate = micRate; taken = 0; }
// the host's IO cycles: 4096 frames every 85.33 ms
static std::vector<int16_t> listen(double seconds, uint32_t frames = 4096) { std::vector<int16_t> all; uint64_t next = clockNs, step = (uint64_t)(frames / 48000.0 * 1e9), end = clockNs + (uint64_t)(seconds * 1e9);
 while (clockNs < end) { if (clockNs >= next) { std::vector<int16_t> b(frames * 2, 0); mic_read(b.data(), frames); for (uint32_t i = 0; i < frames; i++) { CHECK(b[2 * i] == b[2 * i + 1]); all.push_back(b[2 * i]); } next += step; } round_(); } return all; }
static void quietFor(double seconds) { uint64_t end = clockNs + (uint64_t)(seconds * 1e9); while (clockNs < end) round_(); }
static std::string joined() { std::string s; for (auto &c : calls) if (c != "read") s += c + "; "; return s; }
static std::string line(unsigned n) { char t[250]; CHECK(ios6leo_audio_mic_line(n, t, sizeof(t))); return t; }
static double clean(const std::vector<int16_t> &a, size_t from, size_t n) { double s = 0, c = 0, e = 0; for (size_t i = 0; i < n; i++) { double w = 2 * M_PI * tone / 48000 * i; s += a[from + i] * sin(w); c += a[from + i] * cos(w); } s *= 2.0 / n; c *= 2.0 / n; for (size_t i = 0; i < n; i++) { double w = 2 * M_PI * tone / 48000 * i, d = a[from + i] - s * sin(w) - c * cos(w); e += d * d; } double db = 10 * log10((s * s + c * c) / 2 / (e / n)); if (fabs(hypot(s, c) - 8000) >= 500) { printf("amplitude %.0f, %.0f dB\n", hypot(s, c), db); CHECK(!"amplitude"); } return db; }

int main() {
 // 1. off: not one call, nothing written, whatever the client counts
 fresh(0); std::vector<uint32_t> before; engHeader[LEO_AUDIO_SHM_MIC_CLIENT] = 9; before = shared; quietFor(3); CHECK(calls.empty() && shared == before && !cap_ready());
 CHECK(line(0).find("leo_mic=0 now=off") != std::string::npos);
 fresh(1); engHeader[LEO_AUDIO_SHM_MIC_CLIENT] = 9; quietFor(2); CHECK(calls.empty()); puts("OK   leo_mic=0: no call and no write; leo_mic=1: reads by iOS open nothing");
 // 2. iOS records at 8000 and at 16000
 for (uint32_t rate : {8000u, 16000u}) {
  fresh(rate); auto a = listen(6); std::string s = joined(); const char *plan = rate == 8000 ? "8000" : "48000";
  std::string want = "clock " + std::to_string(PCOM_CLK_REGIME_SEC_SEL_SPEED) + " 52 " + (rate == 8000 ? "1" : "4") + "; clock " + std::to_string(PCOM_CLK_REGIME_SEC_ENABLE) + " 52 0; bias 1; path "; char p[20]; snprintf(p, sizeof(p), "%x", ADIE_PATH_HANDSET_TX);
  want += std::string(p) + " 1; plan 1 " + plan + "; stage 1 100; stage 1 1000; acdb 507 " + std::to_string(rate) + "; prepare; standby; commit; unmute; attach 3; open " + std::to_string(rate) + "; start; ";
  if (s != want) { printf("got  %s\nwant %s\n", s.c_str(), want.c_str()); return 1; }
  size_t first = 0; while (first < a.size() && !a[first]) first++; size_t steady = first + 4800; int holes = 0, run = 0; for (size_t i = steady; i < a.size(); i++) { run = a[i] ? 0 : run + 1; if (run == 8) holes++; }
  CHECK(steady + 96000 < a.size()); double db = clean(a, steady, 96000); printf("     rate %u: first sound after %.0f ms, holes %d, tone %.0f dB over everything else\n", rate, first / 48.0, holes, db); CHECK(!holes && db > 35);
  for (unsigned n = 0; n < 5; n++) printf("       %s\n", line(n).c_str()); char t[250]; CHECK(!ios6leo_audio_mic_line(5, t, sizeof(t)));
  CHECK(capPeakNow > 7900 && capPeakNow <= 8000 && capMeanNow > 5000 && capMeanNow < 5200);
  calls.clear(); quietFor(1.5); s = joined(); want = "stop; close; bias 0; stage 1 750; stage 1 600; detach; clock " + std::to_string(PCOM_CLK_REGIME_SEC_DISABLE) + " 52 0; ";
  if (s != want) { printf("got  %s\nwant %s\n", s.c_str(), want.c_str()); return 1; }
  CHECK(capStep == 0 && !engHeader[LEO_AUDIO_SHM_MIC_STATE]); calls.clear(); quietFor(5); CHECK(calls.empty());
  auto b = listen(3); CHECK(clean(b, b.size() - 48000, 48000) > 35); quietFor(1.5); }
 puts("OK   iOS records: order of calls right; closed 1 s after the last read, then no call at all; a second recording works");
 // 3. a DSP that delivers another rate than asked
 fresh(8000); realRate = 16000; auto a = listen(6); CHECK(capUp == 3 && clean(a, a.size() - 96000, 96000) > 35); quietFor(1.5); puts("OK   asked 8000, delivers 16000: noticed, right pitch");
 // 4. every step can fail
 std::string sel = "clock " + std::to_string(PCOM_CLK_REGIME_SEC_SEL_SPEED), en = "clock " + std::to_string(PCOM_CLK_REGIME_SEC_ENABLE), dis = "clock " + std::to_string(PCOM_CLK_REGIME_SEC_DISABLE);
 struct { std::string at; const char *name; int with; unsigned line; } steps[] = {{sel, "bias", -1, 2}, {"path", "path", 5, 2}, {"plan", "path", 5, 2}, {"stage 1 100", "digital", 6, 2}, {"stage 1 1000", "analog", 7, 2}, {"prepare", "prepare", 8, 2}, {"standby", "standby", 9, 2}, {"commit", "commit", 10, 2}, {"attach", "attach", 1, 3}, {"open", "open", 11, 3}, {"start", "wait", 12, 3}, {"read", "run", -2, 4}};
 for (auto &x : steps) { fresh(8000); failAt = x.at; failWith = x.with; last[1] = 77; listen(3); size_t n = calls.size(); CHECK(capStep == 0 && capError && engHeader[LEO_AUDIO_SHM_MIC_STATE] == LEO_AUDIO_STATE_ERROR); listen(2); CHECK(calls.size() == n);
  bool biased = false, clocked = false; for (auto &c : calls) { if (c == "bias 1") biased = true; if (c == "bias 0") biased = false; if (c.find(en) == 0) clocked = true; if (c.find(dis) == 0) clocked = false; } CHECK(!biased && !clocked);
  failAt = ""; quietFor(2); // the app has gone; the error must still be readable
  std::string l0 = line(0), l = line(x.line); size_t p = l.find(std::string(" ") + x.name + "="); bool ok = l0.find(std::string(" at ") + x.name + " status=") != std::string::npos && l0.find("last error=0") == std::string::npos && p != std::string::npos && l.substr(p + 1, l.find(' ', p + 1) - p - 1).find("!!") != std::string::npos; if (!ok) { printf("%s\n%s\n%s\n", x.name, l0.c_str(), l.c_str()); return 1; }
  calls.clear(); auto b = listen(3); CHECK(clean(b, b.size() - 24000, 24000) > 35); quietFor(1.5); }
 puts("OK   a failure at each of 12 calls: closed, bias and clock off, no retry while the app goes on, step still named later, next recording works");
 // 5. no buffer ever comes back; no answer at all; no memory
 fresh(8000); silentDsp = true; listen(4); CHECK(!capStep && capError == LEO_AUDIO_E_READ); silentDsp = false; quietFor(1.5);
 fresh(8000); failAt = "prepare"; failWith = -2; lose = true; listen(4); CHECK(!capStep && capDead); failAt = ""; quietFor(2); calls.clear(); listen(2); CHECK(calls.empty());
 fresh(8000); capVA = 0; noMemory = true; listen(1); CHECK(!capStep && capError == LEO_AUDIO_E_MAP); noMemory = false;
 puts("OK   no buffer back: error and closed; DSP silent: off until the next start; no memory: error");
 // 6. the serial command, the step it stops at, and the playback run ending in the middle
 uint32_t out[8] = {}; fresh(1); CHECK(!cap_test(1000, 0, out) && out[2] >= 16 && (int)out[5] > 7900 && out[0] == CAP_RUN && !capStep);
 fresh(1); engAlive = false; engState = 0; CHECK(!cap_test(500, 0, out) && calls[0] == "engine");
 fresh(1); failAt = "commit"; failWith = 3; CHECK(cap_test(500, 0, out) == LEO_AUDIO_E_ROUTE && out[0] == CAP_COMMIT && out[1] == 3);
 fresh(8000); listen(2); CHECK(capStep == CAP_RUN); cap_finish(); CHECK(!capStep && calls.back().find(dis) == 0); puts("OK   \"mic MS\" with numbers and with the failing step; the end of a playback run closes the microphone first");
 // 7. the output was silent: the plug-in keeps the engine that carries the microphone
 fresh(8000); g.parked = 1; g.quiet = 99999; int16_t two[2048]; mic_read(two, 1024); CHECK(!g.parked && !g.quiet && calls.size() == 1 && calls[0] == "plug-in start"); puts("OK   silent output does not end the engine while something records");
 // 8. the longest text still fits the console's 255 characters
 capStepsDone = capStepsBad = ~0u; for (unsigned i = 0; i <= CAP_DETACH; i++) { capStepResult[i] = -1; capStepMs[i] = 10000; } micMode = 16000; capOpens = capTaken = capUntouched = capReal = capEnd = 4294967295u; capDead = true; capStatus = 4294967295u; capLastError = -16; capFailedAt = CAP_DIGITAL_OFF; char big[600]; size_t most = 0; for (unsigned n = 0; ios6leo_audio_mic_line(n, big, sizeof(big)); n++) most = std::max(most, strlen(big)); printf("     longest line of \"mic s\": %zu\n", most); CHECK(most < 249); puts("OK   no line of \"mic s\" is cut");
}
