// Host test of IOS6LeoGPS.h: the made-up modem of modem\modem_test.cpp on fake shared memory, a made-up locationd that opens
// and closes the device. gps_test MODE [FILE]: FILE gets what locationd would read. All values are invented.
#define main modem_main
#include "modem_test.cpp"
#undef main
static int withGPS = 1;
static bool gps_argn(const char *n, int *v, unsigned) { if (!strcmp(n, "leo_gps") && withGPS) { *v = withGPS; return true; } return false; }
#define PE_parse_boot_argn gps_argn
static IOLock *gps_lock_alloc() { return new IOLock(); }
#define IOLockAlloc gps_lock_alloc
static void IOLockLock(IOLock *l) { if (l->held) { puts("FAIL lock taken twice"); exit(1); } l->held = 1; }
static int IOLockSleep(IOLock *, void *, int) { puts("FAIL not expected here"); exit(1); }
static void IOLockWakeup(IOLock *l, void *, bool) { if (!l->held) { puts("FAIL wakeup without the lock"); exit(1); } }
#define THREAD_UNINT 0
struct IOService { static int resourceMatching(const char *) { return 0; } static int waitForService(int) { return 0; } };
#define bzero(p, n) memset(p, 0, n)
static std::vector<std::pair<uint64_t, void (*)()>> plan;       // what happens at which time
static void change(std::string &s, const char *from, const char *to)
{
    size_t i = s.find(from), e = s.rfind('*'); if (i == std::string::npos) return;
    s = s.substr(1, e - 1); s.replace(i - 1, strlen(from), to);
    unsigned x = 0; for (char c : s) x ^= (uint8_t)c; char t[8]; snprintf(t, 8, "*%02X\r\n", x); s = "$" + s + t;
}
static void test_sleep(unsigned ms)
{
    IOSleep(ms);
    for (auto &s : nmea.tx) {
        if (mode == "hdop") change(s, ",05,1.7,", ",05,3.1,");
        if (mode == "void") change(s, ".0,A,", ".0,V,");
        if (mode == "never") { change(s, ",E,1,05", ",E,0,05"); change(s, ".0,A,", ".0,V,"); }
        if (mode == "guess") change(s, ",E,1,05", ",E,6,05");
        if (mode == "late") change(s, "RMC,101112.0", "RMC,101113.0");
        if (mode == "moving") change(s, "E,0.0,0.0,010120", "E,10.0,90.5,010120");
    }
    while (!plan.empty() && clockNs >= plan[0].first) { auto f = plan[0].second; plan.erase(plan.begin()); f(); }
}
#define IOSleep test_sleep
#include "IOS6LeoGPS.h"
#undef IOSleep
static std::string fed; static unsigned pairs; static bool taken = true; static int nodes;
bool ios6leo_gps_node_make() { nodes++; return true; }
bool ios6leo_gps_node_feed(const char *t, unsigned n) { if (!taken) return false; fed.append(t, n); pairs++; return true; }
static uint64_t offAt, closedAt; static uint32_t otherBusy;
static void in(double s, void (*f)()) { plan.push_back({clockNs + (uint64_t)(s * 1e9), f}); }
static void shut() { ios6leo_gps_node_open(false); closedAt = clockNs; }
static std::string cmd(const char *c) { outText.clear(); ios6leo_gps_command(c, emit); printf("--- gps%s\n%s", c, outText.c_str()); return outText; }
static std::string satText, stateText;
static void look() { satText = cmd(" sat"); stateText = cmd(""); }
static void stop() { cmd(" off"); closedAt = clockNs; }
static void check(bool ok, const char *what) { if (!ok) { printf("FAIL %s\n", what); bad = 1; } }
static void round_()
{
    gps_round(); offAt = clockNs;
    check(!receiver && !theRpc.depth && !gpsLock->held && !audioLock->held && !modemEmit, "something left on after a round");
    check(cbReplies == cbCount || mode == "restart", "a callback was not answered");
    check(modemBusy == otherBusy, "busy flag");
}
int main(int c, char **v)
{
    mode = c > 1 ? v[1] : "normal"; verbose = getenv("V") != 0; withModem = 0;
    ram = (uint8_t *)calloc(1, SMEM_BYTES); item(13, 2048); uint32_t sm = item(85, 32); p(sm + 4, 0x8010029);
    channel(ds, 0, "DS", 0, 0, 1024); channel(rpc, 1, "RPCCALL", 2, 0, 1024); channel(nmea, 5, "GPSNMEA", 27, 0x200, 1024);
    if (mode == "disabled" || mode == "modem1") withGPS = 0;
    if (mode == "modem1") withModem = 1;
    modem_register(); gps_register(); gps_start_worker();
    if (!withGPS) {
        check(!gpsLock && !pending && !nodes && (rpcLock != 0) == (withModem != 0) && !g(rpc.theirs) && !g(sm), "not quiet without leo_gps");
        has(cmd(" on"), "needs leo_gps=1"); check(!pending, "thread started");
        has(run(""), withModem ? "modem answers" : "needs leo_modem=1");
        puts(bad ? "FAILED" : "PASSED"); return bad;
    }
    check(pending == gps_thread, "no worker"); has(run(" gps 20"), "needs leo_modem=1"); modemEmit = 0; check(!g(ds.theirs), "AT channel touched");
    check(!gps_wanted() && procs.empty() && !g(rpc.theirs), "not quiet before anybody asks"); has(cmd(""), "receiver off");
    ios6leo_gps_node_open(true); in(0.5, shut); round_(); check(procs.empty() && !g(rpc.theirs), "receiver on for a short open");
    ios6leo_gps_node_open(true);
    if (mode == "busy") { modemBusy = otherBusy = 1; round_(); check(procs.empty(), "used the modem while busy"); modemBusy = otherBusy = 0; mode = "normal"; }
    if (mode == "nogps") {
        uint64_t t = clockNs; round_(); has(cmd(""), "off, failed"); check(gpsNow.error == -10 && clockNs - t >= 30000000000ULL, "no pause after a failure");
        shut(); cmd(" on 60"); outText.clear(); round_(); has(outText, "error -10"); check(!gps_wanted(), "goes on trying by hand");
    } else if (mode == "never") {
        uint64_t t = clockNs; round_(); double s = (clockNs - t) / 1e9; printf("round took %.0f s\n", s);
        check(s > 719 && s < 730, "search limit"); has(cmd(""), "waits before the next try"); check(!pairs, "sent something"); shut(); check(!gps_wanted(), "wanted");
    } else if (mode == "restart") { // the modem's software starts again while the receiver is on
        in(12, [] { ctl({2}); }); in(80, shut); round_(); check(gpsNow.error == -14 && gps_wanted(), "not noticed"); pairs = 0; round_(); check(pairs > 5, "no positions after the modem's greeting");
    } else {
        taken = mode != "full"; if (mode == "off") { in(20, stop); mode = "normal"; } else { in(20, look); in(30, shut); }
        round_(); printf("pairs %u, off %.2f s after the end\n", pairs, (offAt - closedAt) / 1e9);
        check(offAt - closedAt < 1000000000ULL && procs.back() == 3 && procs[0] == 2, "not stopped cleanly");
        bool none = mode == "hdop" || mode == "void" || mode == "guess" || mode == "late" || mode == "full";
        check(none ? !pairs : pairs > 5, "number of positions");
        if (mode == "hdop") check(gpsNow.held > 5, "not counted as held back");
        if (mode == "full") check(gpsNow.full > 5, "not counted as not taken");
        if (satText.size()) { has(satText, "in view 7, used 5"); has(satText, "  14  45 dB"); has(satText, "  17   0 dB"); has(stateText, "device open");
            for (const char *s : {"0102", "00304", "12.3"}) { has(satText, s, false); has(stateText, s, false); } }
        if (gpsHold) { check(gpsNode && !gps_wanted(), "`gps off` does not hold"); cmd(" auto"); check(gps_wanted(), "`gps auto`"); shut(); }
        check(!gps_wanted(), "wanted after the end"); has(cmd(""), "receiver off");
        for (size_t i = 0; i < sizeof(fix); i++) check(!((uint8_t *)&fix)[i], "position kept in memory");
        if (mode == "normal") { // by hand, no app
            unsigned before = pairs; cmd(" on 20"); outText.clear(); uint64_t t = clockNs; round_(); std::string o = outText; puts(o.c_str()); has(o, "3D fix, satellites seen 7 used 5"); has(o, "receiver off\n");
            for (const char *s : {"0102", "00304", "304.0", "12.3"}) has(o, s, false);
            check(clockNs - t > 19000000000ULL && clockNs - t < 23000000000ULL && !gps_wanted(), "time limit"); (void)before;
            has(cmd(" x"), "usage"); cmd(" on 5"); check(gps_wanted(), "on"); cmd(" off"); check(!gps_wanted(), "off"); cmd(" auto");
        }
    }
    check(all.empty() && !g(ds.theirs), "an AT command was sent");
    if (c > 2) { FILE *f = fopen(v[2], "wb"); fwrite(fed.data(), 1, fed.size(), f); fclose(f); }
    puts(bad ? "FAILED" : "PASSED"); return bad;
}
