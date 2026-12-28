
// The whole way of mobile data on the PC: the made-up modem, the kernel part (IOS6LeoCell.h with leo_modem2=2) and the real leo-cell logic (cell.c, start.c),
// once a second as on the phone. All names, numbers and addresses are invented.
#include "cell.h"
#include "start.h"
static struct leo_cell_brain brain_; static struct leo_start_brain starter_; static struct leo_cell_want want_; static struct leo_start_want begin_ = {1, 1, 0};
static int wifi_, address_, ups_, downs_;
static int d_set(const struct leo_cell_set *s) { return ios6leo_cell_set(s); }
static int d_up(const struct leo_cell_state *s) { OK(!address_ && s->ip[0]); address_ = 1; ups_++; return 0; }
static void d_down() { OK(address_); address_ = 0; downs_++; }
static void d_keep(const struct leo_cell_state *) { OK(address_); }
static int d_nets(unsigned what, unsigned value) { return norder(what, "", LEO_NET_ANY, value); }
static const struct leo_cell_ops dops = {d_set, d_up, d_down, d_keep};
static void second()
{
    struct leo_cell_state s = look(); struct leo_cell_nets n = nets();
    leo_cell_step(&brain_, &s, &want_, wifi_, &dops);
    leo_start_step(&starter_, &n, &s, &begin_, brain_.planed == want_.plane, d_nets);
    in(1, second);
}
static bool up() { return look().link == LEO_CELL_LINK_UP && address_; }
static bool begins(const char *w) { for (auto &a : all) if (a.rfind(w, 0) == 0) return true; return false; }
static bool untouched() { return !dials && !data.opened && !begins("AT+CGDCONT") && !begins("AT+CGATT") && !begins("ATD") && links.empty() && !address_; }

static bool writes46() { for (const char *w : {"AT+WS46=12", "AT+WS46=22", "AT+WS46=25"}) if (sent(w)) return true; return false; }
static int data_scene(S name)
{
    callModel = true; p(0x14, 1); mayHold = audioLock; channel(rpc, 1, "RPCCALL", 2, 0, 1024); stopAt = ~0ULL; set_["typed"] = "yes";
    static struct leo_cell_net net = {&given, net_link, net_input}; OK(!ios6leo_cell_attach(&net));
    void (*const thread)(void *, wait_result_t) = cell_thread;
    strcpy(want_.apn, "test.apn-1");                      // the APN is there; the switch is off unless the scene moves it
    if (name == "d_attach") scene = "attach"; if (name == "d_denied") scene = "denied"; if (name == "d_nosim") scene = "nosim"; if (name == "d_nocard") scene = "nosim"; if (name == "d_roam") scene = "roaming";
    if (name == "d_startoff") { begin_.start = 0; want_.data = 1; }
    if (name == "d_wifi") { wifi_ = 1; want_.data = 1; }
    if (name == "d_saved") want_.data = 1;                // the switch was left on: the phone starts, the SIM, then data
    bool gsm = name.rfind("d_gsm", 0) == 0; if (gsm) set_["gsm"] = "yes";          // only 2G is there
    if (name == "d_gsmkept") { set_["ws"] = "+WS46: (12,22,25)"; set_["wsnow"] = "25"; begin_.type = 2; }     // "2G only" is in the file; the modem has forgotten it
    if (name == "d_gsmauto") { set_["ws"] = "+WS46: (12,22,25)"; set_["wsnow"] = "22"; }                       // automatic on the page, but the modem still holds "3G only"
    started = 0; second();
    if (started) { stopAt = ~0ULL; started(0, 0); } started = thread;
    if (name == "d_startoff") { run(900); OK(all.empty() && g(ds.theirs) != 2 && untouched() && nets().start == LEO_START_OFF); return bad; }
    OK(nets().start == LEO_START_DONE && dsAllowed);
    if (name == "d_saved") { run(120); OK(up() && dials == 1); secrets(console); return bad; }
    run(120); OK(cfun == 1); OK(untouched() && !look().data_wanted);
    if (name == "d_nocard") {                             // no card: judged once, radio off, then silence, whatever leo-cell says
        unsigned more = 0; while (!cellNoCard && more < 240) { run(1); ++more; } printf("no card: judged %u s after the start of the SIM was ready (%.0f s of the model's clock)\n", 120 + more, now_ns() / 1e9); run(240 - more); OK(cfun == 0 && cellNoCard && look().sim == LEO_CELL_SIM_NONE && look().radio == LEO_CELL_RADIO_OFF && look().verdict == LEO_CELL_V_NO_SIM && !look().radio_allowed); size_t n = all.size(); int offs = count("AT+CFUN=0");
        want_.data = 1; run(300); wifi_ = 1; run(60); dark_ = 1; run(1200); dark_ = 0; run(600); OK(all.size() == n && count("AT+CFUN=0") == offs && look().verdict == LEO_CELL_V_NO_SIM && !dials);
#ifdef HD2_TAP                                            // with cell\\calls\\tap of "kernel": a tap on Call is refused at once and does not stay as an order
        ctype(" allow yes"); (void)corder(LEO_CALL_DIAL, 0, "0123456789"); run(5); OK(all.size() == n && !calls_.dialled && !call_waits()); for (auto &k : calls().call) OK(k.state == LEO_CALL_NONE || k.state == LEO_CALL_ENDED);
#endif
        // airplane mode on and off, with a card in it now: everything begins again
        scene = name; wifi_ = 0; want_.plane = 1; run(20); want_.plane = 0; run(120); OK(!cellNoCard && cfun == 1 && look().sim == LEO_CELL_SIM_READY && up() && dials == 1); n = all.size(); run(200); OK(all.size() > n); return bad;
    }
    if (name == "d_dark") {
        run(300); size_t n = all.size(); run(600); size_t lit = all.size() - n; dark_ = 1; n = all.size(); run(3600); size_t night = all.size() - n; OK(lit >= 60 && night <= 90 && night * 4 < lit * 6);
        printf("questions: %u in 10 minutes with the screen on, %u in 60 minutes dark\n", (unsigned)lit, (unsigned)night);
        calls_.ring("+0123456789012"); run(3); OK(calls().call[0].state == LEO_CALL_INCOMING); OK(!corder(LEO_CALL_ANSWER)); run(5); OK(calls_.answered == 1); ctype(" hang"); run(10);      // it rings in the dark
        run(60); dark_ = 0; n = all.size(); run(3); OK(all.size() > n && look().age < 4); n = all.size(); dark_ = 1; run(5); dark_ = 0; run(3); OK(all.size() == n);              // once when it comes on; not each time in a row
        return bad;
    }
    if (gsm) {                                            // default network mode: registered, operator there, and never 3G
        OK(look().voice == LEO_CELL_REG_HOME && look().data == LEO_CELL_REG_HOME && !strcmp(look().carrier, "Test Net"));
        OK(look().access == LEO_CELL_ACCESS_GSM || look().access == LEO_CELL_ACCESS_EDGE);
        if (name != "d_gsmkept" && name != "d_gsmauto") OK(!writes46());          // this modem does not know the command: asked, nothing written
        if (name == "d_gsmkept") {
            OK(set_["wsnow"] == "12" && nets().type == LEO_TYPE_GSM && count("AT+WS46=12") == 1);
            want_.plane = 1; run(20); want_.plane = 0; set_["wsnow"] = "25"; run(120); OK(cfun == 1 && set_["wsnow"] == "12");       // radio off and on, and the modem forgot
            return bad;
        }
        if (name == "d_gsm") return bad;
        if (name == "d_gsmauto") { OK(set_["wsnow"] == "25" && count("AT+WS46=25") == 1); return bad; }
    }
    if (name == "d_off") { run(2000); OK(untouched() && look().voice == LEO_CELL_REG_HOME && look().apn_set); return bad; }
    if (name == "d_wifi") { run(2000); OK(untouched()); return bad; }
    if (name == "d_nosim" || name == "d_denied") { want_.data = 1; run(900); OK(!dials && !address_ && !begins("AT+CGATT") && !begins("AT+CGDCONT")); return bad; }
    if (name == "d_noapn") { want_.apn[0] = 0; want_.data = 1; run(600); OK(!dials && !address_ && !look().data_wanted); return bad; }
    want_.data = 1;                                       // the owner moves the switch
    if (name == "d_roam") {
        run(600); OK(!dials && !address_ && look().link_error == LEO_CELL_E_ROAMING);
        want_.roaming = 1; run(320); OK(up() && dials == 1); want_.roaming = 0; run(20); OK(!up() && !address_ && dials == 1); return bad;
    }
    run(40); OK(up() && dials == 1 && ups_ == 1); if (!up()) { auto s = look(); printf("link %u error %u wanted %u\n", s.link, s.link_error, s.data_wanted); return 1; }
    if (name == "d_attach") { OK(attached); return bad; }
    { auto s = look(); OK(s.ip[0] == 10 && s.ip[3] == 3 && s.dns[0][3] == 5 && s.dns[1][3] == 6 && s.mtu >= 576 && s.mtu <= LEO_CELL_MTU); OK(links.back().up); }
    auto traffic = [&](int n) {
        size_t a = gotIp.size(), b = given.size(); std::vector<S> out, back;
        for (int i = 0; i < n; i++) {
            S o = packet(40 + i * 37 % 1400, i), r = packet(60 + i * 53 % 1400, i + 100); out.push_back(o); back.push_back(r);
            OK(!ios6leo_cell_output((const unsigned char *)o.data(), (unsigned)o.size())); ppp_out(0x21, r); run(0.5);
        }
        run(2); OK(gotIp.size() == a + n && given.size() == b + n);
        for (int i = 0; i < n && gotIp.size() == a + n && given.size() == b + n; i++) OK(gotIp[a + i] == out[i] && given[b + i] == back[i]);
    };
    traffic(60);
    unsigned char probe[40] = {0x45, 0, 0, 40};
    if (name == "d_on") {
        run(3600); OK(up() && dials == 1 && !badFrames); traffic(5);                                            // an hour, still the same connection
        wifi_ = 1; run(25); OK(!up() && !address_ && !links.back().up && hangups >= 1 && dials == 1);           // Wi-Fi goes before it
        OK(ios6leo_cell_output(probe, 40) == -1); run(600); OK(dials == 1 && cfun == 1 && look().voice == LEO_CELL_REG_HOME && !look().ip[0]);
        wifi_ = 0; run(40); OK(up() && dials == 2); traffic(5);
        want_.data = 0; run(20); OK(!up() && !address_ && look().link == LEO_CELL_LINK_DOWN && hangups >= 2 && ios6leo_cell_output(probe, 40) == -1);
        run(2000); OK(dials == 2 && cfun == 1 && look().voice == LEO_CELL_REG_HOME); OK(ups_ == 2 && downs_ == 2);   // the SIM stays on, only data is off
    }
    if (name == "d_drop") {
        online = false; line("NO CARRIER"); run(3); OK(!address_); run(40); OK(up() && dials == 2); traffic(5);
    }
    if (name == "d_plane") {
        want_.plane = 1; run(25); OK(!up() && !address_ && cfun != 1); run(600); OK(dials == 1 && cfun != 1);
        want_.plane = 0; run(90); OK(cfun == 1 && up() && dials == 2); traffic(5);
    }
    if (name == "d_simoff") {                             // "Start SIM Automatically" off while connected
        begin_.start = 0; run(25); OK(!up() && !address_ && cfun != 1); run(600); OK(cfun != 1 && dials == 1);
    }
    if (name == "d_reset") {                              // the modem dies while connected: iOS hears it, nothing is sent any more
        p(smsm() + 4, g(smsm() + 4) | 0x40); p(data.ours, 0); p(ds.ours, 0); run(30); OK(!address_ && !links.back().up); size_t n = all.size(); run(900); OK(all.size() == n && dials == 1 && !address_);
    }
    if (name == "d_call" || name == "d_gsmin") {          // a call comes in while data runs, is answered and ends: its NO CARRIER is not the end of data
        calls_.ring("+0123456789012"); run(4); OK(calls().call[0].state == LEO_CALL_INCOMING); static uint64_t t0; t0 = clockNs; static bool rang; rang = false;
        OK(!corder(LEO_CALL_ANSWER)); for (int i = 0; i < 30 && !rang; i++) { run(0.1); rang = calls_.answered == 1; } OK(rang && clockNs - t0 < 1500000000ULL);
        run(20); OK(!corder(LEO_CALL_HANG)); run(30); OK(calls_.calls.empty() && calls_.answered == 1); OK(up() && dials == 1); traffic(5);
    }
    if (name == "d_gsmout") {                             // the same for a call that is dialled: at once, although data runs
        ctype(" allow yes"); static uint64_t t0; t0 = clockNs; OK(!corder(LEO_CALL_DIAL, 0, "0123456789")); bool went = false;
        for (int i = 0; i < 40 && !went; i++) { run(0.1); went = calls_.dialled == 1; } OK(went && clockNs - t0 < 2000000000ULL);
        run(20); OK(!corder(LEO_CALL_HANG)); run(30); OK(calls_.calls.empty()); OK(up() && dials == 1); traffic(5); return bad;
    }
    if (name == "d_gsmbusy" || name == "d_gsmnoanswer" || name == "d_gsmlost") {        // data stays up whatever becomes of the call
        if (name == "d_gsmbusy") calls_.busyWith = "BUSY"; if (name == "d_gsmnoanswer") calls_.noPickup = true;
        ctype(" allow yes"); OK(!corder(LEO_CALL_DIAL, 0, "0123456789")); run(6); OK(calls_.dialled == 1);
        if (name == "d_gsmbusy") OK(calls_.calls.empty());
        if (name == "d_gsmnoanswer") { run(20); calls_.drop(-1); calls_.line("NO ANSWER"); }
        if (name == "d_gsmlost") { run(10); OK(calls().call[0].state == LEO_CALL_ACTIVE); calls_.drop(-1); calls_.line("NO CARRIER"); }
        run(30); { auto st = calls(); for (auto &k : st.call) OK(k.state == LEO_CALL_NONE || k.state == LEO_CALL_ENDED); } OK(up() && dials == 1); traffic(5); return bad;
    }
    if (name == "d_gsmlate") {                            // the call arrives just while data is being dialled, and data must wait
        want_.data = 0; run(20); OK(!up()); want_.data = 1; in(1.5, [] { calls_.ring("+0123456789012"); }); in(4, [] { OK(!corder(LEO_CALL_ANSWER)); }); run(12); OK(calls_.answered == 1);
        run(10); OK(!corder(LEO_CALL_HANG)); run(60); OK(calls_.calls.empty() && up());
    }
    secrets(outText); secrets(console);
    return bad;
}
