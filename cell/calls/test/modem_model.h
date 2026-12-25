// A made-up modem for the PC tests: calls (27.007) and messages (27.005) as the standards write them, plus the bad habits real modems have.
// All numbers and texts are invented. It proves our side against our idea of the modem, not against the HD2's modem.
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <functional>
#include <map>
#include <string>
#include <vector>
typedef std::string S;
struct Modem {
    struct Call { int id, dir, stat; S number; bool data; };
    S in, out; std::vector<S> got; std::vector<Call> calls; std::map<int, std::pair<int, S>> sim; int places = 20;
    std::vector<std::pair<unsigned long long, std::function<void()>>> plan; unsigned long long t = 1;
    // habits
    bool dead = false, noClcc = false, noCmgl = false, dialLate = false, dialSilent = false, echo = true, simBusy = false, noPrompt = false, hangOnlyAth = false, hangOnlyChup = false, noNumberInClcc = false, stuck = false;
    int sendFails = -1, sendSilent = -1, sent = 0; int waitingBody = 0; std::vector<S> sentPdus; S tones; S busyWith;
    int ringing = 0, dialled = 0, answered = 0;
    void line(const S &s) { out += "\r\n" + s + "\r\n"; }
    void in_(double s, std::function<void()> f) { plan.push_back({t + (unsigned long long)(s * 1000), f}); }
    void time(unsigned long long now) { t = now; for (size_t i = 0; i < plan.size(); i++) if (plan[i].second && t >= plan[i].first) { auto f = plan[i].second; plan[i].second = nullptr; f(); } }
    Call *find(int stat) { for (auto &c : calls) if (c.stat == stat && !c.data) return &c; return nullptr; }
    void ring(const S &number, int times = 20, bool hidden = false)
    {
        calls.push_back({(int)calls.size() + 1, 1, 4, number, false}); const int mine = ++ringing;      // an older caller's plan ends here
        for (int k = 0; k < times; k++) in_(k * 5, [this, number, hidden, mine] { if (mine == ringing && find(4)) { line("RING"); line("+CLIP: \"" + S(hidden ? "" : number) + "\"," + (number[0] == '+' ? "145" : "129") + ",\"\",,\"\"," + (hidden ? "1" : "0")); } });
        in_(times * 5, [this, mine] { if (mine == ringing && find(4)) { drop(4); line("NO CARRIER"); } });
    }
    void drop(int stat) { for (size_t i = calls.size(); i--;) if (!calls[i].data && (stat < 0 || calls[i].stat == stat)) calls.erase(calls.begin() + i); }
    void message(int index, const S &pdu, bool tell = true) { sim[index] = {0, pdu}; if (tell) line("+CMTI: \"SM\"," + std::to_string(index)); }
    void bytes(const S &b)
    {
        if (dead) return;
        for (char c : b) {
            if (waitingBody) {
                if (c == 0x1b) { waitingBody = 0; line("OK"); in.clear(); continue; }
                if (c != 0x1a) { in += c; continue; }
                int octets = waitingBody; waitingBody = 0; S pdu = in; in.clear();
                if ((int)pdu.size() / 2 - 1 != octets) { line("+CMS ERROR: 304"); continue; }
                int n = sent++;
                if (n == sendFails) { in_(1, [this] { line("+CMS ERROR: 38"); }); continue; }
                sentPdus.push_back(pdu);
                if (n == sendSilent) continue;
                in_(2, [this, n] { line("+CMGS: " + std::to_string(n)); line("OK"); });
                continue;
            }
            if (c == 0x1b) continue;
            if (c != '\r') { in += c; continue; }
            S l = in; in.clear(); command(l);
        }
    }
    S cpms() { return std::to_string(sim.size()) + "," + std::to_string(places); }
    void command(const S &c)
    {
        got.push_back(c); if (echo) out += c + "\r";
        auto starts = [&](const char *p) { return c.rfind(p, 0) == 0; };
        if (c == "AT" || c == "AT+CMEE=1" || c == "AT+CRC=0" || c == "AT+CLIP=1") line("OK");
        else if (c == "AT+CMGF=0" || c == "AT+CNMI=2,1,0,0,0") line(simBusy ? "+CMS ERROR: 314" : "OK");
        else if (c == "AT+CPMS=\"SM\",\"SM\",\"SM\"") { if (simBusy) line("+CMS ERROR: 314"); else { line("+CPMS: " + cpms() + "," + cpms() + "," + cpms()); line("OK"); } }
        else if (c == "AT+CPMS?") { line("+CPMS: \"SM\"," + cpms() + ",\"SM\"," + cpms() + ",\"SM\"," + cpms()); line("OK"); }
        else if (c == "AT+CLCC") {
            if (noClcc) { line("ERROR"); return; }
            for (auto &k : calls) line("+CLCC: " + std::to_string(k.id) + "," + std::to_string(k.dir) + "," + std::to_string(k.stat) + "," + (k.data ? "1" : "0") + ",0" + (noNumberInClcc ? "" : ",\"" + k.number + "\"," + (k.number[0] == '+' ? "145" : "129")));
            line("OK");
        } else if (starts("ATD")) {
            S n = c.substr(3); if (n.empty() || n.back() != ';') { printf("FAIL dialled without a semicolon\n"); exit(1); }
            n.pop_back(); dialled++;
            if (!busyWith.empty()) { S why = busyWith; if (why == "ERROR") line(why); else { if (!dialLate) line("OK"); calls.push_back({1, 0, 2, n, false}); in_(2, [this, why] { drop(-1); line(why); }); } return; }
            calls.push_back({(int)calls.size() + 1, 0, 2, n, false});
            if (!dialLate && !dialSilent) line("OK");
            in_(3, [this] { if (Call *k = find(2)) k->stat = 3; });
            in_(8, [this] { if (Call *k = find(3)) { k->stat = 0; if (dialLate) line("OK"); } });
        } else if (c == "ATA") { if (Call *k = find(4)) { k->stat = 0; answered++; in_(0.5, [this] { line("OK"); }); } else line("NO CARRIER"); }
        else if (c == "ATH" || c == "AT+CHUP") { if ((c == "ATH" && hangOnlyChup) || (c != "ATH" && hangOnlyAth)) { line(hangOnlyAth ? "ERROR" : "OK"); return; } if (!stuck) drop(-1); line("OK"); }
        else if (c == "AT+CHLD=0") { drop(5); line("OK"); }
        else if (starts("AT+VTS=")) { tones += c.substr(7); line("OK"); }
        else if (c == "AT+CMGL=4") {
            if (noCmgl) { line("+CMS ERROR: 303"); return; }
            for (auto &m : sim) { line("+CMGL: " + std::to_string(m.first) + "," + std::to_string(m.second.first) + ",\"Shop, A\"," + std::to_string(m.second.second.size() / 2 - 1)); out += m.second.second + "\r\n"; if (!m.second.first) m.second.first = 1; }
            line("OK");
        } else if (starts("AT+CMGR=")) {
            int k = atoi(c.c_str() + 8); if (!sim.count(k)) { line("+CMS ERROR: 321"); return; }
            line("+CMGR: " + std::to_string(sim[k].first) + ",," + std::to_string(sim[k].second.size() / 2 - 1)); out += sim[k].second + "\r\n"; if (!sim[k].first) sim[k].first = 1; line("OK");
        } else if (starts("AT+CMGD=")) { sim.erase(atoi(c.c_str() + 8)); line("OK"); }
        else if (starts("AT+CMGS=")) { if (noPrompt) return; waitingBody = atoi(c.c_str() + 8); out += "\r\n> "; }
        else { printf("FAIL the modem got \"%s\"\n", c.c_str()); exit(1); }
    }
};
// a message from the network, made here on its own (not with leo_sms.h): text in UCS-2 units, or septets for 7 bits
static S hex2(unsigned v) { char t[3]; snprintf(t, sizeof t, "%02X", v & 255); return t; }
static S address(const S &n) { S d = n[0] == '+' ? n.substr(1) : n, r = hex2((unsigned)d.size()) + (n[0] == '+' ? "91" : "81"); if (d.size() & 1) d += 'F'; for (size_t i = 0; i < d.size(); i += 2) { r += d[i + 1]; r += d[i]; } return r; }
static S deliver16(const S &from, const std::u16string &text, S udh = "", const char *time = "62212151030423")   // 26-12-12 15:30:40, +8 h
{
    S body = udh; for (char16_t c : text) body += hex2(c >> 8) + hex2(c);
    return S("00") + (udh.empty() ? "04" : "44") + address(from) + "0008" + time + hex2((unsigned)body.size() / 2) + body;
}
static S deliver7(const S &from, const std::vector<int> &septets, const S &udh = "", const char *dcs = "00")
{
    std::vector<bool> bits; for (size_t i = 0; i < udh.size(); i += 2) { unsigned v = (unsigned)strtoul(udh.substr(i, 2).c_str(), 0, 16); for (int k = 0; k < 8; k++) bits.push_back(v >> k & 1); }
    while (bits.size() % 7) bits.push_back(false);
    for (int s : septets) for (int k = 0; k < 7; k++) bits.push_back(s >> k & 1);
    size_t n = bits.size() / 7; while (bits.size() % 8) bits.push_back(false);
    S body; for (size_t i = 0; i < bits.size(); i += 8) { unsigned v = 0; for (int k = 0; k < 8; k++) v |= (unsigned)bits[i + k] << k; body += hex2(v); }
    return S("00") + (udh.empty() ? "04" : "44") + address(from) + "00" + dcs + "62212151030423" + hex2((unsigned)n) + body;
}
