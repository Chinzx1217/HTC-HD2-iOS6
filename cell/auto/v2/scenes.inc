
// The automatic start (leo_modem2=2) and the search for networks against the made-up modem of work\cell\modem\cell_test.cpp. All names and numbers are invented.
static struct leo_cell_nets nets() { struct leo_cell_nets n; ios6leo_cell_nets(&n); return n; }
static int norder(unsigned what, const char *number = "", unsigned access = LEO_NET_ANY, unsigned value = 0)
{ struct leo_cell_nets_order o = {LEO_NETS_VERSION, what, access, value, ""}; strcpy(o.number, number); return ios6leo_cell_nets_order(&o); }
static int count(const char *c) { int n = 0; for (auto &a : all) n += a == c; return n; }
static uint32_t smsm() { return g(0xd0 + 85 * 16 + 4); }
static bool has(const S &t, const char *w) { return t.find(w) != S::npos; }

static int auto_scene(S name)
{
    callModel = true; p(0x14, 1); mayHold = audioLock; channel(rpc, 1, "RPCCALL", 2, 0, 1024); stopAt = ~0ULL;
    static struct leo_cell_net net = {&given, net_link, net_input}; OK(!ios6leo_cell_attach(&net));
    void (*const thread)(void *, wait_result_t) = cell_thread;
    struct leo_cell_set s = {}; s.version = LEO_CELL_VERSION;
    set_["typed"] = "yes";                          // the owner agreed to leo_modem2=2
    if (name == "leftout") set_["typed"] = "";      // AT+CFUN=1 would fail the test
    int crash = name.rfind("reset", 0) == 0 ? name[5] - '0' : 0;
    static const char *const say[8] = {"", "", "AT", "AT@BRIC=0", "AT+CFUN=0", "AT+CFUN?", "AT+CPIN?", "AT+CFUN=1"};
    if (crash == 1) p(smsm() + 4, g(smsm() + 4) | 0x40); else if (crash) set_["crash"] = say[crash];
    if (name == "nosim" || name == "cme") scene = name == "cme" ? "nopower" : "nosim";
    if (name == "simbusy") set_["cpin"] = "+CME ERROR: 14";
    if (name == "denied") scene = "denied";
    // leo-cell's first words: PLANE only when it is on, else the question
    if (name != "silent" && name != "leftout") { if (name == "plane") { s.key = LEO_CELL_PLANE; s.value = 1; OK(!ios6leo_cell_set(&s)); } s.key = LEO_CELL_ASK; s.value = 60; OK(!ios6leo_cell_set(&s)); }
    // the word of leo-cell or of the page; runs the thread if the kernel made one. -1 refused, 0 no thread, 1 it ran
    auto start = [&](unsigned v) { started = 0; int r = norder(LEO_NETS_START, "", LEO_NET_ANY, v); bool ran = started != 0; if (ran) { stopAt = ~0ULL; started(0, 0); } started = thread; return r ? -1 : (int)ran; };
    OK(nets().start == LEO_START_NONE && norder(LEO_NETS_START, "", LEO_NET_ANY, 3) == -1);
    if (name == "held") {           // the last start ended in a reset: not again until the switch is moved
        OK(start(2) == 0); OK(nets().start == LEO_START_HELD); run(900); OK(all.empty() && g(ds.theirs) != 2 && !look().radio_allowed && look().age == -1); OK(start(2) == -1);
        OK(start(1) == 1); OK(nets().start == LEO_START_DONE && dsAllowed); run(60); OK(cfun == 1 && look().voice == LEO_CELL_REG_HOME); return bad;
    }
    if (name == "off") {            // nothing is ever opened, airplane mode changes nothing; then on, off and on while the phone runs
        OK(start(0) == 0); OK(nets().start == LEO_START_OFF); run(900); s.key = LEO_CELL_PLANE; for (unsigned v : {1U, 0U}) { s.value = v; OK(!ios6leo_cell_set(&s)); run(60); }
        OK(all.empty() && g(ds.theirs) != 2 && !look().radio_allowed && look().age == -1 && look().have && !dsAllowed);
        uint64_t t0 = clockNs; OK(start(1) == 1); OK(nets().start == LEO_START_DONE); run(40); OK(cfun == 1 && look().voice == LEO_CELL_REG_HOME && clockNs - t0 < 75000000000ULL);
        OK(start(0) == 0); OK(nets().start == LEO_START_OFF); run(20); OK(cfun == 0 && !look().radio_allowed); for (unsigned v : {1U, 0U}) { s.value = v; OK(!ios6leo_cell_set(&s)); run(30); } OK(cfun != 1);   // the end of airplane mode does not switch it on
        OK(start(1) == 0); OK(nets().start == LEO_START_DONE); run(40); OK(cfun == 1 && look().voice == LEO_CELL_REG_HOME && count("AT@BRIC=0") == 1); return bad;
    }
    if (name == "takeback") {       // off again before the steps, and in the middle of them
        in(20, [] { OK(!norder(LEO_NETS_START, "", LEO_NET_ANY, 0)); }); OK(start(1) == 1); OK(all.empty() && nets().start == LEO_START_OFF && !dsAllowed);
        in(15, [] { OK(sent("AT") && !dsAllowed && nets().start == LEO_START_RUNNING); OK(!norder(LEO_NETS_START, "", LEO_NET_ANY, 0)); }); OK(start(1) == 1);
        OK(nets().start == LEO_START_OFF && !cellAutoDone && dsAllowed); run(120); OK(cfun == 0 && !sent("AT+CFUN=1")); return bad;
    }
    { auto st = look(); OK(st.have && !st.radio_allowed && !sent("AT")); }
    if (name == "silent" || name == "leftout") { started = thread; run(600); OK(nets().start == LEO_START_NONE && all.empty() && !dsAllowed && !cellAutoDone && g(ds.theirs) != 2); return bad; }
    if (name == "gps") { modemBusy = 1; in(100, [] { OK(all.empty() && nets().start == LEO_START_RUNNING); modemBusy = 0; }); }      // GPS has the modem: the start waits, then goes on
    OK(start(1) == 1);              // reset1: the shared memory is not mapped yet, so the thread is the first to see it; not one AT word then
    if (crash && crash < 7) {
        OK(!dsAllowed && !cellAutoDone && !look().radio_allowed); size_t n = all.size(); if (crash > 1) OK(n && all.back() == say[crash]); else OK(!n && g(ds.theirs) != 2);
        started = thread; run(900); OK(all.size() == n && !sent("AT+CFUN=1") && look().sim == LEO_CELL_SIM_UNKNOWN && norder(LEO_NETS_SCAN) == -1); OK(has(console, "automatic start ended before step") && nets().start == LEO_START_RESET);
        OK(start(1) == 0 && nets().start == LEO_START_NEXT); run(60); OK(all.size() == n); return bad;      // the owner moves the switch: from the next start on
    }
    OK(dsAllowed && cellAutoDone && atStep == 6 && cfun == 0); OK(all.size() >= 5 && all[0] == "AT" && all[1] == "AT@BRIC=0" && all[2] == "AT+CFUN=0");
    OK(has(console, "automatic step 6: passed"));
    started = thread;
    if (name == "plane") {
        size_t n = all.size(); run(100); OK(!look().radio_allowed && cfun == 0 && look().radio == LEO_CELL_RADIO_OFF && norder(LEO_NETS_SCAN) == -1); OK(!sent("AT+CFUN=1")); (void)n;
        s.key = LEO_CELL_PLANE; s.value = 0; OK(!ios6leo_cell_set(&s)); run(60); OK(cfun == 1 && look().voice == LEO_CELL_REG_HOME);     // the plane is gone
        s.value = 1; OK(!ios6leo_cell_set(&s)); run(20); OK(cfun != 1); return bad;
    }
    run(90); OK(cfun == 1 && look().radio_allowed);
    if (crash) { OK(nets().start == LEO_START_RESET); size_t n = all.size(); OK(all.back() == say[7] || look().asked == LEO_CELL_ASK_FAILED); run(900); OK(all.size() == n && look().asked == LEO_CELL_ASK_FAILED); return bad; }
    if (name == "nosim") { OK(look().sim == LEO_CELL_SIM_NONE); run(600); OK(look().sim == LEO_CELL_SIM_NONE && !dials); return bad; }
    if (name == "simbusy") { OK(look().sim == LEO_CELL_SIM_BUSY); set_["cpin"] = ""; run(120); OK(look().sim == LEO_CELL_SIM_READY); return bad; }
    OK(look().sim == LEO_CELL_SIM_READY);
    if (name == "denied") { OK(look().voice == LEO_CELL_REG_DENIED); }
    else OK(look().voice == LEO_CELL_REG_HOME && !strcmp(look().carrier, "Test Net"));
    if (name == "normal" || name == "cme") { OK(calls().ready == LEO_CALL_READY); run(600); OK(cfun == 1 && look().age >= 0 && look().age < 70); }
    if (name == "names") {
        set_["nets"] = "+COPS: (2,\"Test Net\",\"Test\",\"00101\",2),(2,\"Test Net\",\"Test\",\"00101\",0),(2,\"Test Net\",\"Test\",\"00101\",0),(1,\"\xe4\xb8\xad\xe5\",\"\",\"00102\",0),(1, \"  Two  Words \", \"TW\", \"001030\"),"
                       "(3,\"\",\"\",\"00104\",2),(1,\"Longer than any screen of this telephone\",\"L\",\"00105\"),(1,\"no number\",\"x\",\"12\"),(9,\"x\",\"x\",\"00106\"),(1,\"R)(&<\",\"r\",\"00107\",0),,(0,1,2,3,4),(0,1,2)";
        OK(!norder(LEO_NETS_SCAN) && nets().state == LEO_NETS_SEARCHING); run(20); auto n = nets(); OK(n.state == LEO_NETS_DONE && n.round == 1 && n.count == 7);
        OK(!strcmp(n.net[0].name, "Test Net") && n.net[0].access == 2 && n.net[1].access == 0); OK(!strcmp(n.net[2].name, "00102")); OK(!strcmp(n.net[3].name, "Two  Words") && !strcmp(n.net[3].number, "001030"));
        OK(!strcmp(n.net[4].name, "00104") && n.net[4].status == 3); OK(strlen(n.net[5].name) < sizeof(n.net[5].name)); OK(!strcmp(n.net[6].name, "R)(&<"));
        for (unsigned i = 0; i < n.count; i++) for (const char *q = n.net[i].name; *q; q++) OK(*q >= 32 && *q < 127);
        set_["nets"] = "+COPS: ,,(0,1,2,3,4),(0,1,2)"; OK(!norder(LEO_NETS_SCAN)); run(20); n = nets(); OK(n.state == LEO_NETS_DONE && !n.count && n.round == 2);          // really nothing found
        S many = "+COPS: "; for (int i = 10; i < 40; i++) many += "(1,\"Net\",\"N\",\"001" + std::to_string(i) + "\",0),"; set_["nets"] = many; OK(!norder(LEO_NETS_SCAN)); run(20); OK(nets().count == LEO_NETS_MAX);
        set_["nets"] = "ERROR"; OK(!norder(LEO_NETS_SCAN)); run(20); n = nets(); OK(n.state == LEO_NETS_FAILED && n.count == LEO_NETS_MAX && n.round == 4);                      // the old list stays
        set_["nets"] = "+CME ERROR: 30"; OK(!norder(LEO_NETS_SCAN)); run(20); OK(nets().state == LEO_NETS_FAILED);
        set_["name"] = "+COPS: 0,0,\" \xc3\xa9 \",2"; run(70); OK(!look().carrier[0]);
        set_["name"] = "+COPS: 1,2,\"00101\",0"; run(70); OK(sent("AT+COPS=3,0") && !strcmp(look().carrier, "Test Net")); int k = count("AT+COPS=3,0"); run(200); OK(count("AT+COPS=3,0") == k);
    }
    if (name == "pick") {
        OK(norder(LEO_NETS_PICK, "0010") == -1 && norder(LEO_NETS_PICK, "00a01") == -1 && norder(LEO_NETS_PICK, "0010101") == -1 && norder(LEO_NETS_PICK, "00101", 10) == -1);
        OK(!norder(LEO_NETS_PICK, "00101")); OK(nets().pick == LEO_PICK_TRYING); run(15); OK(nets().pick == LEO_PICK_OK && sent("AT+COPS=1,2,\"00101\"")); OK(!sent("AT+COPS=0"));
        OK(!norder(LEO_NETS_PICK, "00101", 2)); run(15); OK(sent("AT+COPS=1,2,\"00101\",2") && nets().pick == LEO_PICK_OK);
        OK(!norder(LEO_NETS_AUTO)); run(15); OK(nets().pick == LEO_PICK_AUTO && !nets().picked[0] && count("AT+COPS=0") == 1);
        // the modem says ERROR at once
        set_["pick"] = "+CME ERROR: 30"; OK(!norder(LEO_NETS_PICK, "00102")); run(30); auto n = nets(); OK(n.pick == LEO_PICK_REFUSED && !n.picked[0] && count("AT+COPS=0") == 2);
        OK(n.asked == LEO_NETS_DONE && n.cause_kind == 0 && n.cause == 13 && !strcmp(n.why, "National roaming not allowed") && n.barred_count == 2 && !strcmp(n.barred[0], "50212") && !strcmp(n.barred[1], "310150"));
        OK(sent("AT+CREG=2") && !has(console, "1A2B"));       // the setting it had is back
        // OK, but the network refuses: seen in the registration
        set_["pick"] = ""; set_["creg"] = "+CREG: 0,3"; OK(!norder(LEO_NETS_PICK, "00103")); run(40); OK(nets().pick == LEO_PICK_REFUSED && count("AT+COPS=0") == 3);
        // OK, and then nothing: not for ever
        set_["creg"] = "+CREG: 0,2"; OK(!norder(LEO_NETS_PICK, "00104")); run(60); OK(nets().pick == LEO_PICK_REFUSED && count("AT+COPS=0") == 4); set_["creg"] = "";
        run(70); OK(look().voice == LEO_CELL_REG_HOME && cfun == 1);
        // airplane mode in the middle
        set_["slow"] = "yes"; OK(!norder(LEO_NETS_PICK, "00105")); static struct leo_cell_set q; q = s; q.key = LEO_CELL_PLANE; q.value = 1; in(5, [] { OK(!ios6leo_cell_set(&q)); }); run(30); OK(cfun != 1 && nets().pick != LEO_PICK_TRYING);
    }
    if (name == "why") {
        OK(!norder(LEO_NETS_WHY) && nets().asked == LEO_NETS_SEARCHING); run(10); OK(nets().asked == LEO_NETS_DONE && nets().cause == 13);
        set_["old"] = "yes"; OK(!norder(LEO_NETS_WHY)); run(10); auto n = nets(); OK(n.asked == LEO_NETS_FAILED && !n.cause && !n.why[0] && !n.barred_count);      // a modem that knows none of them
        for (auto &a : all) OK(a.find("AT+CRSM=2") == S::npos && a.find("CGSN") == S::npos && a.find("CIMI") == S::npos);                                           // reads one file, writes nothing
    }
    if (name == "type") {
        OK(norder(LEO_NETS_TYPE, "", 9, 13) == -1); OK(!norder(LEO_NETS_TYPE, "", 9, 12)); run(8); OK(nets().type_state == LEO_TYPE_NOT_OFFERED && !sent("AT+WS46=12"));      // the modem has no such command
        set_["ws"] = "+WS46: (12,22)"; set_["wsnow"] = "12"; OK(!norder(LEO_NETS_TYPE, "", 9, 25)); run(8); OK(nets().type_state == LEO_TYPE_NOT_OFFERED && !sent("AT+WS46=25"));
        OK(!norder(LEO_NETS_TYPE, "", 9, 22)); run(8); OK(nets().type_state == LEO_TYPE_SET && nets().type == 22 && sent("AT+WS46=22"));
        OK(!norder(LEO_NETS_TYPE, "", 9, 22)); run(8); OK(nets().type_state == LEO_TYPE_SET && count("AT+WS46=22") == 1);                                                   // not written twice
        set_["ws"] = "+WS46: (12-25)"; OK(!norder(LEO_NETS_TYPE, "", 9, 25)); run(8); OK(nets().type_state == LEO_TYPE_SET && nets().type == 25);
        set_["ws"] = "+WS46: (12,22,25)"; set_["wsno"] = "yes"; OK(!norder(LEO_NETS_TYPE, "", 9, 12)); run(8); OK(nets().type_state == LEO_TYPE_REFUSED && nets().type == 25);
    }
    if (name == "leave") {
        set_["long"] = "yes"; OK(!norder(LEO_NETS_SCAN)); in(10, [] { OK(!norder(LEO_NETS_FORGET)); OK(nets().state == LEO_NETS_NONE); }); run(60);
        auto n = nets(); OK(n.state == LEO_NETS_NONE && !n.count && !n.round && count("AT+COPS=?") == 1);                                 // left and gone: no result turns up later, no new search
        OK(!norder(LEO_NETS_SCAN)); in(10, [] { norder(LEO_NETS_FORGET); }); in(12, [] { OK(!norder(LEO_NETS_SCAN)); OK(nets().state == LEO_NETS_SEARCHING); }); run(120);
        n = nets(); OK(n.state == LEO_NETS_DONE && n.count == 1 && count("AT+COPS=?") == 2); OK(look().voice == LEO_CELL_REG_HOME);     // came back: the running search serves it
        // a call comes in during a search and is answered
        ctype(""); OK(!norder(LEO_NETS_SCAN)); in(5, [] { calls_.ring("+0123456789012"); }); in(8, [] { OK(!corder(LEO_CALL_ANSWER)); }); in(16, [] { OK(calls().call[0].state == LEO_CALL_ACTIVE && calls_.answered == 1); OK(norder(LEO_NETS_SCAN) == -1); ctype(" hang"); });
        run(40); OK(calls_.answered == 1 && nets().state == LEO_NETS_FAILED && stops); OK(calls_.calls.empty());
        // airplane mode during a search
        static struct leo_cell_set q; q = s; q.key = LEO_CELL_PLANE; q.value = 1; OK(!norder(LEO_NETS_SCAN)); in(5, [] { OK(!ios6leo_cell_set(&q)); }); run(20); OK(cfun != 1 && nets().state == LEO_NETS_FAILED);
    }
    if (name == "lost") {       // the modem falls silent or goes into reset: nothing says "searching" for ever
        scene = "dead"; OK(!norder(LEO_NETS_SCAN)); OK(!norder(LEO_NETS_WHY)); OK(!norder(LEO_NETS_TYPE, "", 9, 12)); OK(!norder(LEO_NETS_PICK, "00101")); run(60);
        auto n = nets(); OK(n.state == LEO_NETS_FAILED && n.asked == LEO_NETS_FAILED && n.type_state == LEO_TYPE_REFUSED && n.pick == LEO_PICK_REFUSED);
        scene = "normal"; run(60); atOwner = 1; OK(!norder(LEO_NETS_SCAN)); run(45); OK(nets().state == LEO_NETS_FAILED);              // somebody else has the channel
        set_["long"] = "yes"; OK(!norder(LEO_NETS_SCAN)); in(5, [] { p(smsm() + 4, g(smsm() + 4) | 0x40); }); run(30); OK(nets().state == LEO_NETS_FAILED);
        size_t k = all.size(); OK(!norder(LEO_NETS_SCAN)); run(60); OK(nets().state == LEO_NETS_FAILED && all.size() == k);
    }
    secrets(outText); secrets(console);
    return bad;
}
