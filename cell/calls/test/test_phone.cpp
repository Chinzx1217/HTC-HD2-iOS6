// phone.c (what leo-phone decides) on top of the real leo_calls.h and the made-up modem, so the whole way SIM <-> list <-> screen runs here.
#include "../kernel/leo_calls.h"
extern "C" {
#include "../ios/leo_phone.h"
}
#include "modem_model.h"
#include <algorithm>
static int bad; static const char *scene = "";
#define OK(x) do { if (!(x)) { printf("FAIL %s, line %d: %s\n", scene, __LINE__, #x); bad = 1; } } while (0)
static Modem *modem; static leo_calls k; static leo_phone p; static unsigned long long now; static S shown; static int rings, talks, gone; static std::vector<S> told; static int kept;
static std::vector<std::pair<unsigned long long, std::function<void()>>> plan;
static const leo_phone_ops ops = { [](const leo_call_set *s) { return leo_calls_set(&k, s); }, [](const char *n, int h) { rings++; shown = h ? "hidden" : n; }, [](const char *n) { talks++; shown = n; }, [] { gone++; shown = ""; },
    [](const leo_phone_message *m) { told.push_back(S(m->who) + ": " + m->text); }, [] { return (long long)(1700000000 + now / 1000); }, [](const leo_phone_recents *) { kept++; } };
static void turn(unsigned ms) { while (ms--) { now++; modem->time(now); for (size_t i = 0; i < plan.size(); i++) if (plan[i].second && now >= plan[i].first) { auto f = plan[i].second; plan[i].second = nullptr; f(); } if (now % 200 == 0) { static leo_call_state s; int n = 0; do leo_calls_state(&k, &s); while (leo_phone_step(&p, &s, (unsigned)(now / 1000), &ops) && ++n < 64); } } }
static void begin(const char *name)
{
    scene = name; delete modem; modem = new Modem; memset(&k, 0, sizeof k); memset(&p, 0, sizeof p); now = 5000; plan.clear(); shown = ""; rings = talks = gone = 0; told.clear(); k.mode = 2;
    k.io.send = [](void *, const unsigned char *b, unsigned n) { modem->bytes(S((const char *)b, n)); return 0; };
    k.io.pump = [](void *) { S o; std::swap(o, modem->out); leo_calls_feed(&k, (const unsigned char *)o.data(), (unsigned)o.size()); return 0; };
    k.io.nap = [](void *, unsigned ms) { turn(ms); }; k.io.ms = [](void *) { return now; }; k.io.lock = k.io.unlock = k.io.wake = [](void *) {};
}
static void run(double s) { auto end = now + (unsigned long long)(s * 1000); while (now < end) { k.io.pump(0); turn(std::min<unsigned>(leo_calls_step(&k, 1), 200)); } }
static void at(double s, std::function<void()> f) { plan.push_back({now + (unsigned long long)(s * 1000), f}); }
static int ask(unsigned what, unsigned value = 0, const S &number = "", const S &text = "") { static leo_phone_ask a; memset(&a, 0, sizeof a); a.version = 1; a.what = what; a.value = value; a.front = 1; strncpy(a.number, number.c_str(), sizeof a.number); strncpy(a.text, text.c_str(), sizeof a.text); return leo_phone_order(&p, &a, (unsigned)(now / 1000), &ops); }
static int state() { for (auto &c : k.now.call) if (c.state) return c.state; return 0; }
int main()
{
    begin("nobody touches anything"); modem->ring("+15550103", 2); run(30); OK(k.now.ready == LEO_CALL_READY && rings == 1 && gone == 1 && !modem->answered && !modem->dialled && !modem->sent && !talks); for (auto &g : modem->got) OK(g.rfind("ATD", 0) && g != "ATA" && g != "ATH" && g != "AT+CHUP" && g.rfind("AT+CMGD", 0) && g.rfind("AT+CMGS", 0));
    begin("answered in the alert, no screen comes"); run(6); modem->ring("+15550103"); run(3); OK(rings == 1 && shown == "+15550103"); leo_phone_button(&p, 1, (unsigned)(now / 1000), &ops); shown = ""; run(3); OK(modem->answered == 1 && state() == LEO_CALL_ACTIVE && rings == 1); run(4); OK(talks == 1 && shown == "+15550103");
        leo_phone_button(&p, -1, (unsigned)(now / 1000), &ops); run(5); OK(talks == 2); leo_phone_button(&p, 0, (unsigned)(now / 1000), &ops); run(4); OK(state() != LEO_CALL_ACTIVE && modem->calls.empty()); run(20); OK(talks == 2 && rings == 1);
    begin("answered, the screen comes"); run(6); modem->ring("+15550103"); run(3); leo_phone_button(&p, 1, (unsigned)(now / 1000), &ops); for (int i = 0; i < 40; i++) { ask(LEO_PHONE_LOOK); run(0.5); } OK(!talks && state() == LEO_CALL_ACTIVE); run(5); OK(talks == 1); ask(LEO_PHONE_LOOK); run(1); OK(gone >= 1 && shown.empty()); OK(!ask(LEO_PHONE_TONE, '5')); OK(!ask(LEO_PHONE_HANG)); run(3); OK(modem->calls.empty() && modem->tones == "5");
    begin("declined; a second caller"); run(6); modem->ring("", 20, true); run(3); OK(rings == 1 && shown == "hidden"); leo_phone_button(&p, 0, (unsigned)(now / 1000), &ops); run(3); OK(modem->calls.empty()); run(8); modem->ring("15550104"); run(3); OK(rings == 2 && shown == "15550104"); leo_phone_button(&p, -1, (unsigned)(now / 1000), &ops); run(6); OK(rings == 3);
    begin("dialling from the screen"); run(6); OK(ask(LEO_PHONE_DIAL, 0, "15550100") == LEO_PHONE_REFUSED); leo_calls_allow(&k); OK(ask(LEO_PHONE_DIAL, 0, "*#06#") == LEO_PHONE_REFUSED); OK(!ask(LEO_PHONE_DIAL, 0, "15550100")); for (int i = 0; i < 24; i++) { ask(LEO_PHONE_LOOK); run(0.5); } OK(state() == LEO_CALL_ACTIVE && modem->dialled == 1 && !talks);

    begin("recent calls"); run(6); kept = 0; modem->ring("+15550103"); run(4); ask(LEO_PHONE_ANSWER); run(12); ask(LEO_PHONE_HANG); run(8);
        modem->ring("15550104", 2); run(20); modem->ring("", 20, true); run(3); ask(LEO_PHONE_HANG); run(8); leo_calls_allow(&k); OK(!ask(LEO_PHONE_DIAL, 0, "15550100")); run(3); ask(LEO_PHONE_HANG); run(8);
        { auto &r = p.recents; OK(r.count == 4 && kept == 4); OK(r.list[0].kind == LEO_PHONE_INCOMING && S(r.list[0].who) == "+15550103" && r.list[0].seconds >= 9 && r.list[0].seconds <= 13 && r.list[0].time > 1700000000); OK(r.list[1].kind == LEO_PHONE_MISSED && S(r.list[1].who) == "15550104" && !r.list[1].seconds);
          OK(r.list[2].kind == LEO_PHONE_DECLINED && r.list[2].hidden && !r.list[2].who[0]); OK(r.list[3].kind == LEO_PHONE_OUTGOING && S(r.list[3].who) == "15550100" && !r.list[3].seconds);
          static leo_phone q; const unsigned n = (unsigned)((char *)(r.list + r.count) - (char *)&r); OK(!leo_phone_recents_load(&q, &r, n) && q.recents.count == 4 && !memcmp(&q.recents, &r, sizeof r)); OK(leo_phone_recents_load(&q, &r, n - 1) && leo_phone_recents_load(&q, &r, 3) && leo_phone_recents_load(&q, &r, sizeof r + 1));
          static leo_phone_recents w; w = r; w.list[1].who[0] = 7; OK(leo_phone_recents_load(&q, &w, n)); w = r; w.count = 5; OK(leo_phone_recents_load(&q, &w, n)); w = r; memset(w.list[0].who, '1', sizeof w.list[0].who); OK(leo_phone_recents_load(&q, &w, n) && q.recents.count == 4);
          OK(!ask(LEO_PHONE_FORGET, r.list[1].id) && r.count == 3 && S(r.list[1].who) == "" && kept == 5); OK(ask(LEO_PHONE_FORGET, 77) == LEO_PHONE_REFUSED); OK(!ask(LEO_PHONE_FORGET, 0) && !r.count); }
        for (int i = 0; i < 105; i++) { modem->ring(std::to_string(1000 + i), 1); run(16); } OK(p.recents.count == 100 && S(p.recents.list[99].who) == "1104" && S(p.recents.list[0].who) == "1005");

    begin("messages"); { const S a = deliver16("+15550102", u"\u4f60\u597d"), l1 = deliver16("10010", u"\u524d", "0500030A0201"), l2 = deliver16("10010", u"\u540e", "0500030A0202"), half = deliver16("10011", u"\u534a", "0500030B0202");
        modem->sim[2] = {1, a}; run(8); OK(p.count == 1 && told.empty() && !p.list[0].is_new && S(p.list[0].text) == "\xe4\xbd\xa0\xe5\xa5\xbd" && p.list[0].link[0] == 2);
        modem->message(5, l2); run(3); OK(p.count == 1); modem->message(3, l1); run(3); OK(p.count == 2 && told.size() == 1 && told[0] == "10010: \xe5\x89\x8d\xe5\x90\x8e" && p.list[1].links == 2 && p.list[1].is_new); OK(!ask(LEO_PHONE_SEEN, p.list[1].id) && !p.list[1].is_new);
        static leo_call_set s; s.version = 1; s.key = LEO_CALL_SMS_LOOK; leo_calls_set(&k, &s); run(10); OK(p.count == 2 && told.size() == 1);                                  // read again: nothing twice
        modem->message(6, half); run(100); OK(p.count == 2); run(30); OK(p.count == 3 && p.list[2].cut && S(p.list[2].text) == "\xe2\x80\xa6\xe5\x8d\x8a");
        OK(!ask(LEO_PHONE_DELETE, p.list[1].id)); OK(ask(LEO_PHONE_DELETE, 999) == LEO_PHONE_REFUSED); run(3); OK(p.count == 2 && modem->sim.size() == 2 && !modem->sim.count(3) && !modem->sim.count(5));
        modem->message(3, a); run(3); OK(p.count == 3);                                                                                                                         // the same words again, a new message
        OK(ask(LEO_PHONE_SEND, 0, "15550100", "hi") == LEO_PHONE_REFUSED && p.count == 3); leo_calls_allow(&k); OK(ask(LEO_PHONE_SEND, 0, "15550100", "") == LEO_SMS_E_EMPTY && ask(LEO_PHONE_SEND, 0, "1555x", "a") == LEO_SMS_E_NUMBER && ask(LEO_PHONE_SEND, 0, "1", S(1900, 'a')) == LEO_SMS_E_LONG);
        OK(!ask(LEO_PHONE_SEND, 0, "15550100", "hi")); OK(p.count == 4 && p.list[3].from_us && p.list[3].sent == LEO_SMS_SEND_NOW && ask(LEO_PHONE_DELETE, p.list[3].id) == LEO_PHONE_REFUSED); run(6); OK(p.list[3].sent == LEO_SMS_SEND_DONE && modem->sent == 1 && !ask(LEO_PHONE_DELETE, p.list[3].id)); }
    begin("binary and silent ones are not shown"); { S b = deliver16("1", u"x"); b.replace(b.size() - 2 * (1 + 2) - 14 - 2, 2, "04"); modem->sim[1] = {0, b}; run(8); OK(!p.count && told.empty() && modem->sim.size() == 1); }
    begin("more than the list holds"); modem->places = 255; for (int i = 1; i <= 130; i++) modem->sim[i] = {1, deliver16("1", std::u16string(2, (char16_t)(0x4e00 + i)))}; run(60); OK(p.count == LEO_PHONE_KEEP);
    { static leo_phone_ask a; memset(&a, 'x', sizeof a); OK(leo_phone_order(&p, &a, 9, &ops) == LEO_PHONE_REFUSED); a.version = 1; a.what = LEO_PHONE_SEND; OK(leo_phone_order(&p, &a, 9, &ops) == LEO_PHONE_REFUSED); }
    puts(bad ? "FAILED" : "PASSED"); return bad;
}
