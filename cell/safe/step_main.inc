// New main() behind modem_test.cpp (check.py puts them together): the lock, the steps, the RESET in the middle, `modem why`.
static void none_open(const char *when) { if (g(ds.theirs) || !all.empty()) { printf("FAIL %s touched DS\n", when); bad = 1; } }
int main(int c, char **v)
{
    std::string s = c > 1 ? v[1] : "good"; verbose = getenv("V") != 0; mode = "normal";
    ram = (uint8_t *)calloc(1, SMEM_BYTES); item(13, 2048); smsmAt = item(85, 32); p(smsmAt + 4, 0x8010029);
    channel(ds, 0, "DS", 0, 0, 1024); channel(rpc, 1, "RPCCALL", 2, 0, 1024); channel(nmea, 5, "GPSNMEA", 27, 0x200, 1024);
    uint32_t e = item(6, 200), l = item(408, 2000);
    strcpy((char *)ram + e, "invented.c 00123 Error Fatal 490154203237518 end"); memcpy(ram + l, "\1\2\0R0=0x00000001\nTask \"ds\"\0\0\0" "89012345678901234567 x", 52);
    if (s == "mode2") withAt = 2; if (s == "mode3") withAt = 3; if (s == "cell") withCell = 1;
    modem_register();
    std::string t = run(" why"); has(t, "no RESET"); has(t, "invented.c 00123 Error Fatal *************** end"); has(t, "Task \"ds\""); has(t, "******************** x"); has(t, "49015", false); has(t, "89012", false);
    none_open("why"); run(" ch"); none_open("ch");
    if (withAt) {
        run(" yes"); size_t i = 0; while (i < all.size() && all[i] != "AT@BRIC=0") i++;
        if (i != 1 || all[2] != (withAt == 3 ? "AT+CFUN=0" : "AT")) { puts("FAIL order of the first commands"); bad = 1; }
        size_t n = all.size(); run(" yes"); for (; n < all.size(); n++) if (all[n].find("BRIC") != std::string::npos) { puts("FAIL twice"); bad = 1; }
    } else {
        has(run(""), "Locked"); has(run(" yes"), "Locked"); if (ios6leo_check_radio() != -1) { puts("FAIL check"); bad = 1; } none_open("a locked command");
        if (s == "cell") { has(run(" step 1"), "leo_cell=0"); none_open("step with leo_cell"); puts(bad ? "FAILED" : "PASSED"); return bad; }
        has(run(" step"), "refused"); has(run(" step 2"), "refused"); has(run(" step 7"), "refused"); none_open("a refused step");
        static const char *const cmd[7] = {"", "", "AT", "AT@BRIC=0", "AT+CFUN=0", "AT+CFUN?", "AT+CPIN?"};
        int hit = s.rfind("crash", 0) == 0 ? s[5] - '0' : 0; if (hit > 1) crashOn = cmd[hit]; if (hit == 1) crashOpen = true;
        size_t sent = 0;
        for (int n = 1; n <= 6; n++) {
            if (s == "skip3" && n == 3) { has(run(" step 5"), "refused"); continue; }
            uint64_t was = clockNs; char q[12]; snprintf(q, 12, " step %d", n); t = run(q);
            if (n > 1) sent++; if (all.size() != sent || (n > 1 && all.back() != cmd[n])) { puts("FAIL not exactly one command"); bad = 1; }
            if (n == hit) { has(t, "RESET, "); has(t, "invented.c"); has(t, "PASSED", false); if (clockNs - was > 2000000000ULL) { puts("FAIL seen late"); bad = 1; }
                size_t k = all.size(); has(run(q), "Switch the phone off"); has(run(" yes"), "Locked"); has(run(" why"), "is in RESET"); if (all.size() != k) bad = 1; break; }
            has(t, "PASSED"); if (clockNs - was < 60000000000ULL) { puts("FAIL watched too short"); bad = 1; }
        }
        if (!hit) { if (!dsAllowed) bad = 1; has(run(" yes"), "Test Net"); }
        else if (dsAllowed) { puts("FAIL unlocked"); bad = 1; }
    }
    for (auto &a : all) for (const char *x : {"CFUN=1", "COPS=", "ATD", "CGSN", "CIMI", "CPIN="}) if (a.find(x) != std::string::npos) { puts("FAIL forbidden command"); bad = 1; }
    puts(bad ? "FAILED" : "PASSED"); return bad;
}
