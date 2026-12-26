
// New main() behind modem_test.cpp (check.py puts them together). All values are invented.
#define NEED(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); bad = 1; } } while (0)
static bool in(const std::string &t, const char *w) { return t.find(w) != std::string::npos; }
int main(int c, char **v)
{
    std::string s = c > 1 ? v[1] : "good"; verbose = getenv("V") != 0; mode = "normal"; bad = 0;
    ram = (uint8_t *)calloc(1, SMEM_BYTES); item(13, 2048); smsmAt = item(85, 32); p(smsmAt + 4, 0x8010029); p(0x14, 1);
    channel(ds, 0, "DS", 0, 0, 1024); channel(rpc, 1, "RPCCALL", 2, 0, 1024); channel(nmea, 5, "GPSNMEA", 27, 0x200, 1024);
    uint32_t e = item(6, 200), l = item(336, 400); strcpy((char *)ram + e, "invented.c 00123 Error Fatal"); strcpy((char *)ram + l, "log 490154203237518 end");
    if (s != "off" && s != "oldargs" && s != "cell") args["leo_modem2"] = 1;
    if (s == "oldargs") args["leo_at"] = 3;
    if (s == "cell") args["leo_cell"] = 2;
    if (s == "sick") p(smsmAt + 4, 0x8010069);
    if (s == "notwaiting") p(ds.ours, 0);
    if (s == "refused") refuse = "AT@BRIC=0";
    modem_register();
    auto quiet = [&] { return g(ds.theirs) == 0 && all.empty(); };
    std::string t = run(" look");
    NEED(in(t, s == "sick" || s == "notwaiting" ? "NOT as in a healthy" : "as in every healthy")); NEED(quiet());
    run(" why"); run(" ch"); NEED(in(run(" yes"), "Locked")); NEED(in(run(""), "Locked")); NEED(ios6leo_check_radio() == -1); NEED(!dsAllowed); NEED(quiet());
    if (s == "off" || s == "oldargs" || s == "cell") { NEED(in(run(" step 1"), "leo_modem2=1")); NEED(quiet()); puts(bad ? "FAILED" : "PASSED"); return bad; }
    if (s == "sick" || s == "notwaiting") { run(" step 1"); NEED(quiet()); NEED(in(run(" step 2"), "refused") || s == "sick"); NEED(quiet()); puts(bad ? "FAILED" : "PASSED"); return bad; }
    NEED(in(run(" step 2"), "refused")); NEED(in(run(" step 4"), "refused")); NEED(in(run(" step"), "refused")); NEED(quiet());
    static const char *const cmd[7] = {"", "", "AT", "AT@BRIC=0", "AT+CFUN=0", "AT+CFUN?", "AT+CPIN?"};
    int hit = s.rfind("crash", 0) == 0 ? s[5] - '0' : 0; if (hit > 1) crashOn = cmd[hit]; if (hit == 1) crashOpen = true;
    size_t sent = 0;
    for (int n = 1; n <= 6; n++) {
        char q[20]; snprintf(q, 20, " step %d", n);
        if (n == 3) { NEED(in(run(q), "owner's yes")); NEED(in(run(" step 4"), "refused")); NEED(all.size() == sent); strcat(q, " yes"); }
        uint64_t was = clockNs; t = run(q); if (n > 1) sent++;
        NEED(all.size() == sent); if (n > 1) NEED(all.back() == cmd[n]);
        if (s == "refused" && n == 3) { NEED(in(t, "not passed")); NEED(in(run(" step 4"), "refused")); NEED(!dsAllowed); break; }
        if (n == hit) {
            NEED(in(t, "RESET, ")); NEED(in(t, "smsm modem 8010029 -> 8010069")); NEED(in(t, "invented.c")); NEED(in(t, "log *************** end")); NEED(!in(t, "PASSED")); NEED(!in(t, "49015"));
            NEED(clockNs - was < 2000000000ULL); size_t k = all.size(); NEED(in(run(q), "Switch the phone off")); NEED(in(run(" yes"), "Locked")); NEED(all.size() == k); NEED(!dsAllowed);
            printf("%s", t.c_str()); break;
        }
        NEED(in(t, "PASSED")); NEED(clockNs - was >= 60000000000ULL);
    }
    if (s == "good") { NEED(dsAllowed); size_t k = all.size(); NEED(in(run(" yes"), "Test Net")); for (; k < all.size(); k++) NEED(!in(all[k], "BRIC") && !in(all[k], "CFUN=")); }
    for (auto &a : all) for (const char *x : {"CFUN=1", "COPS=", "ATD", "CGSN", "CIMI", "CPIN="}) NEED(!in(a, x));
    puts(bad ? "FAILED" : "PASSED"); return bad;
}
