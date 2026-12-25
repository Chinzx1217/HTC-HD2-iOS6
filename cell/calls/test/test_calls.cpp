// leo_calls.h against the made-up modem of modem_model.h. Time is made up too: every scene runs in moments.
#include "../kernel/leo_calls.h"
#include "../leo_sms.h"
#include "modem_model.h"
#include <algorithm>
static int bad; static const char *scene = "";
#define OK(x) do { if (!(x)) { printf("FAIL %s, line %d: %s\n", scene, __LINE__, #x); bad = 1; } } while (0)
struct Bench {
    Modem modem; leo_calls m; unsigned long long now = 1000; int locked = 0; bool channel = true; bool answers = true; std::vector<std::pair<unsigned long long, std::function<void()>>> plan;
    static Bench *of(void *c) { return (Bench *)c; }
    void turn(unsigned ms) { while (ms--) { now++; modem.time(now); for (size_t i = 0; i < plan.size(); i++) if (plan[i].second && now >= plan[i].first) { auto f = plan[i].second; plan[i].second = nullptr; f(); } } }
    Bench(unsigned mode = 2, bool watch = true)
    {
        memset(&m, 0, sizeof m); m.mode = mode; m.now.level = 2;
        m.io.context = this;
        m.io.send = [](void *c, const unsigned char *b, unsigned n) { Bench *k = of(c); if (k->locked) { puts("FAIL lock held while sending"); exit(1); } if (!k->channel) return -1; k->modem.bytes(S((const char *)b, n)); return 0; };
        m.io.pump = [](void *c) { Bench *k = of(c); if (k->locked) { puts("FAIL lock held while reading"); exit(1); } if (!k->channel) return -1; S o; std::swap(o, k->modem.out); size_t i = 0; while (i < o.size()) { size_t n = std::min<size_t>(1 + rand() % 40, o.size() - i); leo_calls_feed(&k->m, (const unsigned char *)o.data() + i, (unsigned)n); i += n; } return 0; };
        m.io.nap = [](void *c, unsigned ms) { if (of(c)->locked) { puts("FAIL sleeps with the lock"); exit(1); } of(c)->turn(ms); };
        m.io.ms = [](void *c) { return of(c)->now; };
        m.io.lock = [](void *c) { if (of(c)->locked++) { puts("FAIL deadlock"); exit(1); } };
        m.io.unlock = [](void *c) { if (--of(c)->locked) { puts("FAIL unlock"); exit(1); } };
        m.io.wake = [](void *) {};
        modem.time(now);
        if (watch) { OK(!order(LEO_CALL_WATCH, 1)); run(6); }
    }
    int order(unsigned key, unsigned value = 0, const char *number = "") { static leo_call_set s; memset(&s, 0, sizeof s); s.version = LEO_CALL_VERSION; s.key = key; s.value = value; strncpy(s.number, number, sizeof s.number); return leo_calls_set(&m, &s); }
    void later(double s, std::function<void()> f) { plan.push_back({now + (unsigned long long)(s * 1000), f}); }
    void run(double seconds)
    {
        const unsigned long long end = now + (unsigned long long)(seconds * 1000);
        while (now < end) { m.io.pump(this); unsigned w = leo_calls_step(&m, answers); if (!w) { puts("FAIL no pause"); exit(1); } turn(std::min<unsigned>(w, 200)); }
        // whatever happened, nothing private stays behind where it is not needed
        for (unsigned char b : m.line) if (b && !m.length) { printf("FAIL %s: a line is left\n", scene); bad = 1; break; }
        if (!(m.orders >> LEO_CALL_DIAL & 1)) for (char b : m.want.number) OK(!b);
        if (!(m.orders >> LEO_CALL_SMS_SEND & 1)) { bool z = true; for (size_t i = 0; i < sizeof m.want.part; i++) if (((char *)m.want.part)[i]) z = false; OK(z); }
    }
    leo_call_state see() { leo_call_state s; leo_calls_state(&m, &s); return s; }
    int count(const char *c) { int n = 0; for (auto &g : modem.got) if (g == c) n++; return n; }
    int beginning(const char *c) { int n = 0; for (auto &g : modem.got) if (g.rfind(c, 0) == 0) n++; return n; }
    int state() { auto s = see(); for (auto &c : s.call) if (c.state) return c.state; return 0; }
    int send(const char *number, const S &text) { static leo_call_set s; memset(&s, 0, sizeof s); struct leo_sms_out o[LEO_SMS_PARTS]; int n = leo_sms_submit(number, text.c_str(), 5, o); if (n < 0) return n; s.version = LEO_CALL_VERSION; s.key = LEO_CALL_SMS_SEND; s.value = n; for (int i = 0; i < n; i++) { s.part[i].bytes = o[i].bytes; memcpy(s.part[i].pdu, o[i].pdu, LEO_SMS_PDU); } return leo_calls_set(&m, &s); }
    std::vector<S> fetch() { std::vector<S> r; for (int i = 0; i < 300; i++) { auto s = see(); if (!s.sms_serial) break; struct leo_sms_in in; if (leo_sms_deliver(s.sms.pdu, s.sms.bytes, &in)) r.push_back(std::to_string(s.sms.index) + "/" + std::to_string(s.sms.stat) + "/" + in.from + "/" + in.text); else r.push_back("?"); OK(order(LEO_CALL_SMS_TAKEN, s.sms_serial + 7) == -1); OK(!order(LEO_CALL_SMS_TAKEN, s.sms_serial)); OK(order(LEO_CALL_SMS_TAKEN, s.sms_serial) == -1); } return r; }
};
static const S PDU = deliver16("+15550102", u"\u4f60\u597d");
int main()
{
    scene = "nothing is said before it is wanted"; { Bench b(2, false); b.run(600); OK(b.modem.got.empty()); OK(b.see().ready == LEO_CALL_NOT_WATCHING); OK(b.order(LEO_CALL_DIAL, 0, "+15550100") == -1); }
    scene = "off"; { Bench b(0, false); OK(b.order(LEO_CALL_WATCH, 1) == -1); b.run(10); OK(b.modem.got.empty()); }
    scene = "watching"; { Bench b; OK(b.see().ready == LEO_CALL_READY); b.run(3600); OK(b.modem.got.size() < 12); OK(b.see().sms_total == 20); for (auto &g : b.modem.got) for (const char *q : {"CFUN", "CPIN", "CGSN", "CIMI", "CNUM", "CCFC", "CLCK", "ATD", "CMGS", "COPS", "&W", "CSAS"}) OK(g.find(q) == S::npos); }
    scene = "only watching"; { Bench b(1); OK(b.see().have == LEO_CALL_CAN_WATCH); leo_calls_allow(&b.m); OK(!b.see().allowed_seconds); OK(b.order(LEO_CALL_DIAL, 0, "+15550100") == -1); OK(b.send("+15550100", "x") == -1); b.modem.ring("+15550103"); b.run(3); OK(b.state() == LEO_CALL_INCOMING); OK(b.order(LEO_CALL_ANSWER) == -1); OK(b.order(LEO_CALL_HANG) == -1); OK(b.order(LEO_CALL_SMS_DELETE, 1) == -1); b.run(110); OK(b.see().ended == LEO_CALL_END_MISSED && !leo_calls_alive(&b.m)); OK(!b.count("ATA") && !b.count("ATH") && !b.count("AT+CHUP")); }
    scene = "no yes, no call"; { Bench b; OK(b.order(LEO_CALL_DIAL, 0, "+15550100") == -1); OK(b.send("+15550100", "x") == -1); b.run(20); OK(!b.modem.dialled && !b.modem.sent); leo_calls_allow(&b.m); OK(b.see().allowed_seconds >= 119); b.run(121); OK(!b.see().allowed_seconds); OK(b.order(LEO_CALL_DIAL, 0, "+15550100") == -1); OK(!b.modem.dialled); }
    scene = "a refused number does not use up the yes"; { Bench b; leo_calls_allow(&b.m); for (const char *n : {"", "+", "*#06#", "**21*15550100#", "12;", "12\r", "1 2", "+1a", "+1555010012345678901234"}) OK(b.order(LEO_CALL_DIAL, 0, n) == -1); OK(b.see().allowed_seconds); OK(!b.order(LEO_CALL_DIAL, 0, "+15550100")); }
    for (int kind = 0; kind < 3; kind++) {
        scene = kind == 0 ? "a call from us" : kind == 1 ? "a call from us, the modem says OK only when it is answered" : "a call from us, no answer to ATD";
        Bench b; b.modem.dialLate = kind == 1; b.modem.dialSilent = kind == 2; leo_calls_allow(&b.m); OK(!b.order(LEO_CALL_DIAL, 0, "+15550100")); OK(b.state() == LEO_CALL_DIALLING && leo_calls_talks(&b.m)); OK(!b.see().allowed_seconds); OK(b.order(LEO_CALL_DIAL, 0, "+15550101") == -1);
        b.run(1); if (!kind) { b.run(4); OK(b.state() == LEO_CALL_RINGS_THERE); } b.run(14); OK(b.state() == LEO_CALL_ACTIVE); OK(b.count("ATD+15550100;") == 1 && b.modem.dialled == 1); auto s = b.see(); OK(S(s.call[0].number) == "+15550100" && !s.call[0].incoming && s.call[0].seconds >= 4);
        for (char c : S("12*#0")) OK(!b.order(LEO_CALL_TONE, (unsigned)c));
        OK(b.order(LEO_CALL_TONE, 'A') == -1); OK(!b.order(LEO_CALL_MUTE, 1) && !b.order(LEO_CALL_OUT, 1) && !b.order(LEO_CALL_LEVEL, 6)); OK(b.order(LEO_CALL_LEVEL, 7) == -1 && b.order(LEO_CALL_OUT, 2) == -1); b.run(3); OK(b.modem.tones == "12*#0"); s = b.see(); OK(s.muted && s.out == LEO_CALL_OUT_SPEAKER && s.level == 6);
        if (kind == 2) { b.modem.drop(-1); b.run(3); OK(b.see().ended == LEO_CALL_END_NORMAL); } else { OK(!b.order(LEO_CALL_HANG)); b.run(2); OK(b.modem.calls.empty() && b.see().ended == LEO_CALL_END_NORMAL); }
        OK(b.state() == LEO_CALL_ENDED); b.run(6); OK(!b.state()); s = b.see(); OK(!s.muted && s.out == LEO_CALL_OUT_EAR && s.level == 6 && !s.call[0].number[0]); OK(b.order(LEO_CALL_TONE, '1') == -1);
        OK(b.order(LEO_CALL_DIAL, 0, "+15550100") == -1); b.run(5); OK(b.modem.dialled == 1);
    }
    scene = "hung up while the modem still dials"; { Bench b; b.modem.dialLate = true; leo_calls_allow(&b.m); OK(!b.order(LEO_CALL_DIAL, 0, "+15550100")); b.later(1.5, [&] { OK(!b.order(LEO_CALL_HANG)); }); auto t = b.now; b.run(3.5); OK(b.modem.calls.empty() && !leo_calls_alive(&b.m)); OK(b.now - t < 4200); }
    scene = "hung up before anything went out"; { Bench b; leo_calls_allow(&b.m); OK(!b.order(LEO_CALL_DIAL, 0, "+15550100")); OK(!b.order(LEO_CALL_HANG)); b.run(5); OK(!b.modem.dialled && !leo_calls_alive(&b.m)); }
    for (const char *why : {"BUSY", "NO ANSWER", "NO CARRIER", "ERROR"}) for (int late = 0; late < 2; late++) for (int old = 0; old < 2; old++) { scene = why; Bench b(2, false); b.modem.noClcc = old; b.order(LEO_CALL_WATCH, 1); b.run(6); b.modem.dialLate = late; b.modem.busyWith = why; leo_calls_allow(&b.m); OK(!b.order(LEO_CALL_DIAL, 0, "15550100")); b.run(5); OK(!leo_calls_alive(&b.m)); unsigned e = b.see().ended; S w = why; OK(e == (w == "BUSY" ? LEO_CALL_END_BUSY : w == "NO ANSWER" ? LEO_CALL_END_NO_ANSWER : w == "ERROR" || late ? LEO_CALL_END_REFUSED : LEO_CALL_END_NORMAL)); }
    for (int old = 0; old < 2; old++) for (int hid = 0; hid < 2; hid++) {
        scene = "a call to us"; Bench b(2, false); b.modem.noClcc = old; b.order(LEO_CALL_WATCH, 1); b.run(6); b.modem.noNumberInClcc = hid; b.modem.ring("+15550103", 20, hid); b.run(2.5); auto s = b.see(); OK(b.state() == LEO_CALL_INCOMING && s.call[0].incoming); OK(S(s.call[0].number) == (hid ? "" : "+15550103") && s.call[0].hidden == hid); OK(!leo_calls_talks(&b.m)); b.run(9); OK(!b.modem.answered && b.state() == LEO_CALL_INCOMING);
        OK(b.order(LEO_CALL_DIAL, 0, "1") == -1); OK(!b.order(LEO_CALL_ANSWER)); b.run(2); OK(b.modem.answered == 1 && b.state() == LEO_CALL_ACTIVE && leo_calls_talks(&b.m)); b.run(60); OK(b.see().call[0].seconds >= 60 && b.see().call[0].seconds <= 63); OK(b.order(LEO_CALL_ANSWER) == -1);
        b.modem.drop(-1); b.modem.line("NO CARRIER"); b.run(2.5); OK(b.see().ended == LEO_CALL_END_NORMAL && !leo_calls_alive(&b.m));
    }
    for (int old = 0; old < 2; old++) { scene = "nobody takes it"; Bench b(2, false); b.modem.noClcc = old; b.order(LEO_CALL_WATCH, 1); b.run(6); b.modem.ring("15550104", 3); b.run(35); OK(b.see().ended == LEO_CALL_END_MISSED && !leo_calls_alive(&b.m)); int c = b.see().change; b.run(300); OK(b.see().change - c <= 2); }
    for (int only = 0; only < 3; only++) { scene = "refused by us"; Bench b; b.modem.hangOnlyAth = only == 1; b.modem.hangOnlyChup = only == 2; b.modem.ring("15550104"); b.run(3); OK(!b.order(LEO_CALL_HANG)); b.run(4); OK(b.modem.calls.empty() && !leo_calls_alive(&b.m) && b.see().ended == LEO_CALL_END_NORMAL); int n = (int)b.modem.got.size(); b.run(30); OK((int)b.modem.got.size() == n); }
    scene = "a call that cannot be ended is still shown"; { Bench b; b.modem.stuck = true; b.modem.ring("15550104"); b.run(2); b.order(LEO_CALL_ANSWER); b.run(2); b.order(LEO_CALL_HANG); b.run(30); OK(b.state() == LEO_CALL_ACTIVE); OK(b.count("ATH") + b.count("AT+CHUP") == LEO_CALLS_TRIES); b.modem.stuck = false; b.order(LEO_CALL_HANG); b.run(3); OK(!leo_calls_alive(&b.m)); }
    scene = "the list of calls stops working in a call"; { Bench b; b.modem.ring("15550104"); b.run(2); b.order(LEO_CALL_ANSWER); b.run(2); b.modem.noClcc = true; b.run(20); OK(b.state() == LEO_CALL_ACTIVE); b.modem.drop(-1); b.modem.line("NO CARRIER"); b.run(2); OK(!leo_calls_alive(&b.m)); }
    scene = "a second call waits"; { Bench b; b.modem.ring("15550104"); b.run(2); b.order(LEO_CALL_ANSWER); b.run(2); b.modem.calls.push_back({2, 1, 5, "15550105", false}); b.modem.line("+CCWA: \"15550105\",129,1"); b.run(2); auto s = b.see(); OK(s.call[1].state == LEO_CALL_WAITING && S(s.call[1].number) == "15550105"); OK(!b.order(LEO_CALL_HANG_WAITING)); b.run(2); s = b.see(); OK(s.call[0].state == LEO_CALL_ACTIVE && s.call[1].state == LEO_CALL_ENDED && b.modem.calls.size() == 1); }
    scene = "data is no call"; { Bench b; b.modem.calls.push_back({1, 0, 0, "*99***1#", true}); b.modem.line("NO CARRIER"); b.run(5); OK(!b.state()); b.modem.ring("15550104"); b.run(3); OK(b.state() == LEO_CALL_INCOMING); auto s = b.see(); OK(!s.call[1].state); b.order(LEO_CALL_HANG); b.run(3); OK(!leo_calls_alive(&b.m) && b.modem.calls.size() == 1); }
    scene = "watching begins in the middle of a call"; { Bench b(2, false); b.modem.calls.push_back({1, 1, 0, "15550104", false}); b.order(LEO_CALL_WATCH, 1); b.run(5); OK(b.state() == LEO_CALL_ACTIVE); OK(b.order(LEO_CALL_WATCH, 0) == -1); b.order(LEO_CALL_HANG); b.run(3); OK(!leo_calls_alive(&b.m)); OK(!b.order(LEO_CALL_WATCH, 0)); size_t n = b.modem.got.size(); b.run(100); OK(b.modem.got.size() == n); }

    scene = "messages on the SIM"; for (int one = 0; one < 2; one++) { Bench b(1, false); b.modem.noCmgl = one; b.modem.sim[3] = {1, PDU}; b.modem.sim[7] = {0, deliver7("10086", {'O', 'K'})}; b.modem.sim[8] = {3, PDU}; b.modem.sim[9] = {0, ""}; b.order(LEO_CALL_WATCH, 1); b.run(9); auto f = b.fetch(); OK(f.size() == 2 && f[0] == "3/1/+15550102/\xe4\xbd\xa0\xe5\xa5\xbd" && f[1] == "7/0/10086/OK"); OK(b.see().sms_used == 4); OK(b.modem.sim.size() == 4); b.run(100); OK(b.fetch().empty()); OK(!b.order(LEO_CALL_SMS_LOOK)); b.run(8); OK(b.fetch().size() == 2); OK(!b.beginning("AT+CMGD")); }
    scene = "a message comes"; { Bench b; b.modem.message(5, PDU); b.modem.message(6, PDU); b.run(4); OK(b.fetch().size() == 2); OK(b.see().sms_used == 2); OK(!b.order(LEO_CALL_SMS_DELETE, 5)); OK(b.order(LEO_CALL_SMS_DELETE, 0) == -1 && b.order(LEO_CALL_SMS_DELETE, 256) == -1); b.run(3); OK(b.modem.sim.size() == 1 && b.count("AT+CMGD=5") == 1 && b.see().sms_used == 1); }
    scene = "a message comes the direct way"; { Bench b; b.modem.out += "\r\n+CMT: ,25\r\n" + PDU + "\r\n"; b.run(2); auto f = b.fetch(); OK(f.size() == 1 && f[0].rfind("65535/0/", 0) == 0); }
    scene = "a very full SIM"; { Bench b(2, false); b.modem.places = 200; for (int i = 1; i <= 150; i++) b.modem.sim[i] = {0, deliver16("1", std::u16string(1, (char16_t)(0x4e00 + i)))}; b.order(LEO_CALL_WATCH, 1); b.run(8); std::map<S, int> all; for (int k = 0; k < 3; k++) { for (auto &x : b.fetch()) all[x]++; b.run(8); } OK(all.size() == 150); }
    scene = "many at once"; { Bench b; for (int i = 1; i <= 40; i++) b.modem.message(i, PDU); b.run(8); OK(b.fetch().size() >= 40); }
    scene = "the SIM is busy at the start"; { Bench b(2, false); b.modem.simBusy = true; b.modem.message(1, PDU, false); b.order(LEO_CALL_WATCH, 1); b.run(30); OK(b.see().ready == LEO_CALL_READY && b.fetch().empty()); b.modem.simBusy = false; b.run(30); OK(b.fetch().size() == 1); }
    scene = "messages while it rings"; { Bench b; b.modem.message(1, PDU); b.modem.ring("15550104"); b.run(3); OK(b.state() == LEO_CALL_INCOMING); b.order(LEO_CALL_ANSWER); b.run(20); OK(b.state() == LEO_CALL_ACTIVE && b.fetch().size() == 1); }

    scene = "a message from us"; { Bench b; leo_calls_allow(&b.m); OK(!b.send("+15550100", "hellohello")); OK(b.send("+15550100", "again") == -1); b.run(5); auto s = b.see(); OK(s.send == LEO_SMS_SEND_DONE && s.send_parts == 1); OK(b.modem.sentPdus.size() == 1 && b.modem.sentPdus[0] == "0001000891515510000000" "0AE8329BFD4697D9EC37"); OK(b.send("+15550100", "again") == -1); b.run(60); OK(b.modem.sent == 1); }
    S longText; for (int i = 0; i < 100; i++) longText += "\xe4\xbd\xa0\xe5\xa5\xbd";
    scene = "a long one"; { Bench b; leo_calls_allow(&b.m); OK(!b.send("+15550100", longText)); b.run(15); OK(b.see().send == LEO_SMS_SEND_DONE && b.see().send_parts == 3 && b.modem.sentPdus.size() == 3); }
    scene = "refused by the network"; { Bench b; b.modem.sendFails = 0; leo_calls_allow(&b.m); OK(!b.send("+15550100", longText)); b.run(15); OK(b.see().send == LEO_SMS_SEND_FAILED && b.modem.sent == 1); }
    scene = "refused in the middle"; { Bench b; b.modem.sendFails = 1; leo_calls_allow(&b.m); OK(!b.send("+15550100", longText)); b.run(15); OK(b.see().send == LEO_SMS_SEND_PARTLY && b.see().send_parts == 1 && b.modem.sent == 2); }
    scene = "no answer to a message: never sent twice"; { Bench b; b.modem.sendSilent = 0; leo_calls_allow(&b.m); OK(!b.send("+15550100", "x")); b.run(300); OK(b.see().send == LEO_SMS_SEND_UNSURE && b.modem.sent == 1); }
    scene = "no prompt"; { Bench b; b.modem.noPrompt = true; leo_calls_allow(&b.m); OK(!b.send("+15550100", "x")); b.run(30); OK(b.see().send == LEO_SMS_SEND_FAILED && !b.modem.sent); b.modem.ring("1"); b.run(3); OK(b.state() == LEO_CALL_INCOMING); }
    scene = "a PDU that is no message to send"; { Bench b; leo_calls_allow(&b.m); static leo_call_set s; memset(&s, 0, sizeof s); s.version = 1; s.key = LEO_CALL_SMS_SEND; s.value = 1; s.part[0].bytes = 20; s.part[0].pdu[1] = 2; OK(leo_calls_set(&b.m, &s) == -1); s.value = 7; OK(leo_calls_set(&b.m, &s) == -1); s.version = 2; OK(leo_calls_set(&b.m, &s) == -1); }

    scene = "the modem goes away"; { Bench b; b.modem.ring("15550104"); b.run(2); b.order(LEO_CALL_ANSWER); b.run(2); b.modem.dead = true; b.run(20); OK(b.m.silent >= 3); b.answers = false; b.run(5); OK(b.see().ready == LEO_CALL_NO_MODEM && b.see().ended == LEO_CALL_END_NO_MODEM && !leo_calls_alive(&b.m)); leo_calls_allow(&b.m); OK(b.order(LEO_CALL_DIAL, 0, "1") == -1); b.modem.dead = false; b.modem.calls.clear(); b.answers = true; b.run(10); OK(b.see().ready == LEO_CALL_READY); }
    scene = "the channel closes in the middle"; { Bench b; leo_calls_allow(&b.m); b.modem.dialLate = true; b.order(LEO_CALL_DIAL, 0, "15550100"); b.later(1, [&] { b.channel = false; }); b.run(3); OK(b.see().ended == LEO_CALL_END_NO_MODEM && !leo_calls_alive(&b.m)); }
    scene = "rubbish from the modem"; { srand(9); Bench b; static const char *const w[] = {"RING", "+CLCC:", "+CLIP:", "+CMTI:", "+CMGL:", "+CMGR:", "+CPMS:", "+CCWA:", "+CMT:", "\"", ",", "1", "4", "99999999999", "OK", "\r\n", ">", "NO CARRIER", "0004", "\xff", " ", "+"}; for (int i = 0; i < 200000; i++) { S s; for (int k = rand() % 12; k; k--) s += w[rand() % (sizeof w / sizeof *w)]; if (rand() % 50 == 0) s += S(900, 'A'); s += "\r\n"; leo_calls_feed(&b.m, (const unsigned char *)s.data(), (unsigned)s.size()); OK(b.m.news_count <= LEO_CALLS_NEWS && b.m.seen_count <= LEO_CALL_MAX && b.m.box_in - b.m.box_out <= LEO_CALLS_BOX && !b.locked); b.m.seen_count = 0; } b.fetch(); b.run(60); OK(!leo_calls_alive(&b.m)); OK(!b.modem.dialled && !b.modem.sent && !b.modem.answered); }
    puts(bad ? "FAILED" : "PASSED"); return bad;
}
