// IOS6LeoVoice.h with every DSP, codec, clock and amplifier call written down instead of done. Checks the order, that everything opened is
// closed again whichever step fails, and when the way is changed, muted or tried again. It says nothing about the real DSP.
// voice_part.inc = LeoRun, amp_enable() and teardown() of the real IOS6LeoAudio.cpp, cut out by check.py.
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <string>
#include <vector>
typedef std::string S; typedef int wait_result_t; typedef void *thread_t;
#define THREAD_NULL 0
#define KERN_SUCCESS 0
#define IOS6_LEO_BACKGROUND_THREAD_PRIORITY 31
#define ALOG(...) ((void)snprintf(note, sizeof note, __VA_ARGS__))
static char note[300];
struct IOLock { int held; }; static IOLock *IOLockAlloc() { return new IOLock(); }
static void IOLockLock(IOLock *l) { if (l->held++) { puts("FAIL deadlock"); exit(1); } } static void IOLockUnlock(IOLock *l) { if (--l->held) { puts("FAIL unlock"); exit(1); } }
#define bzero(p, n) memset(p, 0, n)
struct LeoDal { int k; }; struct LeoSession { LeoDal dal; uint32_t session; };
static LeoSession sControl, sStream; static LeoDal dAdie; static uint32_t last[8]; static bool dspLost, plug; static IOLock *audioLock = IOLockAlloc(); static volatile bool voiceWanted;
enum { AUDIO_OP_CLOSE = 14 };
#include "voice_defs.inc"
static std::vector<S> did; static int failAt; static S f(const char *k, unsigned a = 0, unsigned b = 0) { char t[80]; snprintf(t, sizeof t, "%s %x %x", k, a, b); return t; }
static int step(const S &s) { if (!audioLock->held) { puts("FAIL without audioLock"); exit(1); } did.push_back(s); return (int)did.size() == failAt ? 7 : 0; }
static int bring_up() { return step("up"); }
static void last_reset() {} static void fail_status(int v) { last[1] = (uint32_t)v; }
static int dal_f0(LeoDal *, uint32_t op, uint32_t a) { return step(f(op == DAL_OP_OPEN ? "codec open" : "codec close", a)); }
static int dal_f1(LeoDal *, uint32_t op, uint32_t a, uint32_t b) { return step(f(op == ADIE_OP_SET_PATH ? "path" : op == ADIE_OP_SET_FREQ_PLAN ? "plan" : "go", a, b)); }
static int audio_ioctl(LeoSession *, uint32_t cmd, const uint32_t *w, uint32_t) { return step(cmd == IOCTL_SET_DEVICE_VOL ? f("vol", w[2], w[3]) : cmd == IOCTL_SET_DEVICE_MUTE ? f(w[3] ? "mute tx" : "mute rx", w[2], w[4]) : cmd == IOCTL_SWITCH_PREPARE ? f("switch", w[2], w[4]) : cmd == IOCTL_SWITCH_STANDBY ? S("standby") : S("commit")); }
static void acdb_update(uint32_t id, uint32_t rate, uint32_t, uint32_t) { (void)step(f("acdb", id, rate)); }
static int clock_call(uint32_t cmd, uint32_t a, uint32_t b) { return step(f(cmd == PCOM_CLK_REGIME_SEC_ENABLE ? "clock on" : cmd == PCOM_CLK_REGIME_SEC_DISABLE ? "clock off" : "speed", a, b)); }
static bool jack_in() { return plug; }
static void receiver_enable(bool on) { (void)step(on ? "ear on" : "ear off"); } static void headset_enable(bool on, bool) { (void)step(on ? "jack on" : "jack off"); } static void speaker_enable(bool on, bool) { (void)step(on ? "loud on" : "loud off"); }
static void mic_bias(bool on, bool = true) { (void)step(on ? "mic on" : "mic off"); } static void session_end(LeoSession *) {}
static void service() {}
#include "voice_part.inc"
#include "../leo_call_abi.h"
static int polls; static std::function<void(int)> script;
static void IOSleep(unsigned) { if (++polls > 5000) { puts("FAIL never ends"); exit(1); } if (script) script(polls); }
static void (*begun)(void *, wait_result_t); static int starts;
static int kernel_thread_start_priority(void (*g)(void *, wait_result_t), void *, int, thread_t *) { begun = g; starts++; return 0; }
static void thread_deallocate(thread_t) {} static void thread_terminate_self() {}
extern "C" { void ios6leo_voice_want(int, unsigned, unsigned, unsigned); unsigned ios6leo_voice_now(unsigned *); }
#include "../kernel/IOS6LeoVoice.h"
static int bad;
#define OK(x) do { if (!(x)) { printf("FAIL line %d (fail at %d): %s\n", __LINE__, failAt, #x); bad = 1; } } while (0)
static int at(const S &s) { for (size_t i = 0; i < did.size(); i++) if (did[i].rfind(s, 0) == 0) return (int)i; return -1; }
static int count(const S &s) { int n = 0; for (auto &d : did) n += d.rfind(s, 0) == 0; return n; }
static void go(std::function<void(int)> s) { did.clear(); polls = 0; script = s; if (begun) { auto g = begun; begun = nullptr; g(0, 0); } OK(!audioLock->held); }
static void closed() { OK(count("clock on") >= count("clock off")); OK((count("clock on 32") > 0) == (count("clock off 32") > 0) || failAt); OK(at("codec open") < 0 || at("codec close") >= 0 || failAt == at("codec open") + 1); for (const char *w : {"ear", "loud", "jack", "mic"}) OK(count(S(w) + " on") <= count(S(w) + " off")); }
int main()
{
    ios6leo_voice_want(0, 0, 0, 2); OK(!starts && !voiceLock && ios6leo_voice_now(0) == LEO_CALL_VOICE_OFF);     // nobody calls: nothing at all
    ios6leo_voice_want(1, LEO_CALL_OUT_EAR, 0, 2); OK(starts == 1 && voiceWanted && ios6leo_voice_now(0) == LEO_CALL_VOICE_STARTING);
    unsigned way = 9;
    go([&](int n) { if (n == 2) { OK(ios6leo_voice_now(&way) == LEO_CALL_VOICE_ON && way == LEO_CALL_OUT_EAR); } if (n == 3) ios6leo_voice_want(1, 0, 1, 2); if (n == 5) ios6leo_voice_want(1, 0, 0, 6); if (n == 20) ios6leo_voice_want(0, 0, 0, 2); });
    OK(ios6leo_voice_now(0) == LEO_CALL_VOICE_OFF); closed();
    OK(at("vol 107ac88 fffffb50") < at("ear on") && at("vol") > 0);                                                  // -1200 mB before the ear hears anything
    OK(at("clock on 32") < at("codec open") && at("codec open") < at("path 10740f7 0") && at("path 10740f7 0") < at("switch 107ac88 0") && at("switch 107ac88 0") < at("ear on"));
    OK(at("ear on") < at("speed 34 1") && at("mic on") < at("path 10740f6 1") && at("path 10740f6 1") < at("switch 107ac8d 100") && at("switch 107ac8d") < at("mute rx 108df3c 0"));
    OK(count("mute tx 107ac8d 1") == 1 && count("mute tx 107ac8d 0") == 2 && at("vol 107ac88 0") > 0);
    OK(at("mute rx 108df3c 1") < at("mic off") && at("mic off") < at("ear off"));                                     // the microphone goes first
    // loudspeaker and back, then a plug
    ios6leo_voice_want(1, 0, 1, 2); go([&](int n) { if (n == 5) ios6leo_voice_want(1, LEO_CALL_OUT_SPEAKER, 1, 2); if (n == 10) { OK(ios6leo_voice_now(&way) == LEO_CALL_VOICE_ON && way == LEO_CALL_OUT_SPEAKER); ios6leo_voice_want(1, 0, 1, 2); } if (n == 15) plug = true; if (n == 60) { OK(ios6leo_voice_now(&way) == LEO_CALL_VOICE_ON && way == LEO_CALL_OUT_HEADSET); ios6leo_voice_want(0, 0, 0, 2); } });
    closed(); OK(count("ear on") == 2 && count("loud on") == 1 && count("jack on") == 1 && count("mute tx") == 4 && count("mute tx 1081512 1") == 1 && at("path 10740fc 1") > 0 && at("path 10740fb 0") > 0); OK(did.back() == "vol 107ac8a fffffda8"); plug = false;
    // every single step fails once: all is closed, it is not tried again in the same way, but in another one and in the next call
    ios6leo_voice_want(1, 0, 0, 2); go([](int n) { if (n == 2) ios6leo_voice_want(0, 0, 0, 2); }); int all = at("mute rx 108df3c 0") + 1; OK(all > 20);
    for (int k = 1; k <= all; k++) {
        failAt = k; ios6leo_voice_want(1, 0, 0, 2); int s = starts; go([](int n) { if (n == 2) ios6leo_voice_want(0, 0, 0, 2); });
        closed(); S why = did[k - 1]; const bool harmless = why.rfind("acdb", 0) == 0 || why == "ear on" || why == "mic on" || why.rfind("speed", 0) == 0;
        if (ios6leo_voice_now(0) != LEO_CALL_VOICE_FAILED) { OK(harmless); continue; }
        OK(strstr(note, "NO SOUND")); ios6leo_voice_want(1, 0, 0, 2); ios6leo_voice_want(1, 0, 0, 3); OK(starts == s); failAt = 0;
        ios6leo_voice_want(1, LEO_CALL_OUT_SPEAKER, 0, 2); OK(starts == s + 1); go([](int n) { if (n == 2) ios6leo_voice_want(0, 0, 0, 2); }); closed();
    }
    failAt = 0; ios6leo_voice_want(1, 0, 0, 2); go([](int n) { if (n == 3) dspLost = true; }); OK(ios6leo_voice_now(0) == LEO_CALL_VOICE_FAILED); closed(); dspLost = false;
    ios6leo_voice_want(0, 0, 0, 2); OK(ios6leo_voice_now(0) == LEO_CALL_VOICE_OFF); int s = starts; ios6leo_voice_want(1, 0, 0, 2); OK(starts == s + 1);
    puts(bad ? "FAILED" : "PASSED"); return bad;
}
