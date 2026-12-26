// The whole way with the real files: steps, registration, incoming call, outgoing call, message, data, a channel that goes away. check.py puts it into a copy
// of work\cell\modem\cell_test.cpp behind calls\test\glue_scenes.inc. All numbers are invented.
static int path_scene()
{
    void (*const cell)(void *, wait_result_t) = started; static struct leo_cell_net net = {&given, net_link, net_input}; p(0x14, 1); mayHold = audioLock; channel(rpc, 1, "RPCCALL", 2, 0, 1024);
    auto modem = [&](const char *c) { outText.clear(); console.clear(); stopAt = ~0ULL; ios6leo_modem_command(c, emit); if (started != cell) started(0, 0); started = cell; return outText + console; };
    auto has = [](const S &t, const char *w) { return t.find(w) != S::npos; };
    auto cells = [&](const char *c, double s) { outText.clear(); console.clear(); type(c); run(s); return outText + console; };
    struct leo_cell_set o; memset(&o, 0, sizeof o); o.version = 1; unsigned ticket;
    auto locked = [&] {     // nothing the programs on the phone may ask gets through or waits for later
        o.key = LEO_CELL_DATA; o.value = 1; OK(ios6leo_cell_set(&o) == -1); o.key = LEO_CELL_ASK; OK(ios6leo_cell_set(&o) == -1); o.key = LEO_CELL_RADIO_ASK; OK(ios6leo_cell_page(&o, 77, &ticket) == -1 && !ticket);
        OK(corder(LEO_CALL_WATCH, 1) == -1); type(" test"); type(" radio on yes"); ctype(" watch on"); ctype(" answer"); ctype(" allow yes"); OK(corder(LEO_CALL_DIAL, 0, "0123456789") == -1); OK(!look().have);
    };
    OK(!ios6leo_cell_attach(&net)); locked(); run(300); OK(all.empty() && !g(ds.theirs) && !dsAllowed);
    static const char *const step[6] = {" step 1", " step 2", " step 3 yes", " step 4", " step 5", " step 6"}; static const char *const says[6] = {"", "AT", "AT@BRIC=0", "AT+CFUN=0", "AT+CFUN?", "AT+CPIN?"};
    for (int n = 0; n < 6; n++) {
        size_t k = all.size(); OK(has(modem(step[n]), "PASSED")); OK(all.size() == k + (n > 0)); if (n) OK(all.back() == says[n]);
        if (n < 5) { locked(); run(120); OK(all.size() == k + (n > 0) && !dsAllowed); OK(has(modem(" look"), "healthy, DS is open")); }
    }
    size_t k = all.size(); run(300); OK(dsAllowed && all.size() == k && !cfun);                                                                   // unlocked, and still silent
    // registration: off -> only looks; on needs the yes
    OK(has(cells(" test", 60), "the radio is off")); OK(!cfun && !sent("AT+CFUN=1")); OK(has(cells(" radio on", 30), "owner has to agree")); OK(!cfun);
    set_["typed"] = "yes"; OK(has(cells(" radio on yes", 60), "registered, calls and data")); set_["typed"] = ""; OK(cfun == 1);
    // a call to us, answered on the serial line
    ctype(" watch on"); run(8); OK(calls().ready == LEO_CALL_READY); outText.clear(); ctype(" answer"); OK(has(outText, "refused"));
    in(1, [] { calls_.ring("+0123456789012"); }); in(3, [] { OK(calls().call[0].state == LEO_CALL_INCOMING && !voiceAsked); outText.clear(); ctype(" answer"); OK(outText.find("call: ok") != S::npos); });
    in(7, [] { OK(calls().call[0].state == LEO_CALL_ACTIVE && voiceAsked && calls_.answered == 1); ctype(" hang"); }); run(20); OK(!voiceAsked && calls_.calls.empty() && !calls_.dialled);
    // a call from us: a yes for each, nonsense never
    OK(corder(LEO_CALL_DIAL, 0, "0123456789") == -1); ctype(" allow yes"); for (const char *x : {"", "+", "12a", "0123456789012345678901"}) OK(corder(LEO_CALL_DIAL, 0, x) == -1);
    OK(calls().allowed_seconds); OK(!corder(LEO_CALL_DIAL, 0, "0123456789")); in(12, [] { OK(calls().call[0].state == LEO_CALL_ACTIVE && voiceAsked); ctype(" hang"); }); run(20); OK(calls_.dialled == 1 && calls_.calls.empty());
    calls_.message(4, MESSAGE); run(3); OK(calls().sms_serial && calls().sms.index == 4);
    type(" apn test.apn-1 user secret"); type(" data on"); run(30); OK(look().link == LEO_CELL_LINK_UP && dials == 1);
    // the channel goes away: it must not be opened a second time by anything
    p(ds.ours, 0); run(120); p(ds.ours, 1); k = all.size(); const uint32_t mine = g(ds.theirs); type(" test"); run(200); (void)modem(" yes"); OK(all.size() == k && g(ds.theirs) == mine && mine != 1 && g(ds.ours) != 2);
    if (getenv("V")) puts(console.c_str());
    puts(bad ? "FAILED" : "PASSED"); return bad;
}
