/* The real leo_wifi_sdio.c behind the tree's own firmware stand-in (wifi-tests\association_fixture.c, its main renamed by
 * check.py, GET_BSSID answered from ap_attached / ap_mac). It shows what our code does with an event, not what the
 * phone's firmware really sends. */
static unsigned ap_attached = 1, ap_mac = 9;
#include "fixture.inc"
#define CHECK(x) do { if (!(x)) { fprintf(stderr, "%s line %d: %s\n", name, __LINE__, #x); exit(1); } } while (0)
#define SEC 1000000000ULL
static const char *name;

static void send_event(unsigned type, unsigned status, unsigned reason, unsigned flags, unsigned mac)
{
    uint8_t b[74] = {0}, *e = b + 4;
    b[0] = 0x10; netput(e + 12, 0x886c, 2); netput(e + 14, 0x8001, 2); e[20] = 0x10; e[21] = 0x18;
    netput(e + 22, 1, 2); netput(e + 24, 1, 2); netput(e + 26, flags, 2); netput(e + 28, type, 4);
    netput(e + 32, status, 4); netput(e + 36, reason, 4); e[48] = 2; e[53] = (uint8_t)mac;
    wire_frame(1, b, sizeof(b));
    CHECK(leo_wifi_session_poll(live, 8, 1000000U) >= 0);
}
/* The worker's loop: poll and one qualify every 20 ms. */
static void run_ms(unsigned ms)
{
    uint64_t end = S.ns + ms * 1000000ULL;
    while (S.ns < end) {
        command_n = 0;
        CHECK(leo_wifi_session_poll(live, 8, 1000000U) >= 0);
        CHECK(leo_wifi_session_qualify(live, 2000000U) >= 0);
        S.ns += 20000000ULL;
    }
}
static void start(const char *n, int hold, unsigned mode)
{
    name = n; open_live(); bf_live_reply = associate_reply; security_mode = mode; command_n = 0;
    ap_attached = 1; ap_mac = 9; firmware_auth_status = 6;
    leo_wifi_session_hold(live, hold);
    CHECK(!leo_wifi_session_join(live, (const uint8_t *)"lab", 3, mode, mode == 2 ? pmk : 0));
    send_event(16, 0, 0, 1, 9); send_event(0, 0, 0, 0, 9);
    if (mode == 2) send_event(46, 6, 0, 0, 10);
    run_ms(200); CHECK(state().link_up && !state().hold);
}
static void end(void) { close_live(); printf("ok  %s\n", name); }

int main(void)
{
    static const unsigned losses[][3] = {{16, 0, 0}, {18, 0, 0}, {5, 0, 0}, {6, 0, 7}, {11, 0, 8}, {12, 0, 8}, {16, 1, 1}};
    for (unsigned i = 0; i < 32; i++) pmk[i] = (uint8_t)(i * 7U);
    for (unsigned mode = 1; mode <= 2; mode++) for (unsigned i = 0; i < 7; i++) {
        const unsigned *l = losses[i];
        start("off: a loss event ends the link at once", 0, mode);
        send_event(l[0], l[1], l[2], l[1], 9); CHECK(!state().link_up && !state().association && !state().hold); close_live();

        start("on: still attached, the link stays", 1, mode);
        uint32_t generation = state().link_generation;
        send_event(l[0], l[1], l[2], l[1], 9); CHECK(state().link_up && state().hold && state().association_reason == l[2]);
        run_ms(1000); CHECK(state().link_up && !state().hold && state().hold_kept == 1 && !state().hold_roamed);
        CHECK(state().link_generation == generation); run_ms(60000); CHECK(state().link_up); close_live();

        start("on: not attached, lost after 4 s and not before", 1, mode);
        ap_attached = 0; send_event(l[0], l[1], l[2], l[1], 9);
        run_ms(3500); CHECK(state().link_up && state().hold);
        run_ms(1000); CHECK(!state().link_up && !state().association && !state().hold && state().hold_lost == 1 && !state().fault); close_live();
    }
    puts("ok  7 loss events, open and WPA2, option off / attached / not attached");

    start("on: attached again after 2 s", 1, 2);
    ap_attached = 0; send_event(16, 0, 0, 0, 9); run_ms(2000); CHECK(state().hold);
    ap_attached = 1; run_ms(1500); CHECK(state().link_up && !state().hold && state().hold_kept == 1); end();

    start("on: roamed to another access point, then lost there", 1, 2);
    send_event(11, 0, 8, 0, 9); ap_mac = 7; run_ms(1500); CHECK(state().link_up && state().hold_roamed == 1);
    send_event(6, 0, 7, 0, 9); CHECK(!state().hold); /* the old one no longer matters */
    ap_attached = 0; send_event(6, 0, 7, 0, 7); run_ms(5000); CHECK(!state().link_up && state().hold_lost == 1); end();

    start("on: link up from another access point", 1, 2);
    send_event(16, 0, 0, 1, 7); CHECK(state().link_up && state().hold); ap_mac = 7;
    run_ms(1500); CHECK(state().link_up && !state().hold && state().hold_roamed == 1); end();

    start("on: attached but the key is not good", 1, 2);
    firmware_auth_status = 4; send_event(16, 0, 0, 0, 9); run_ms(5000); CHECK(!state().link_up && state().hold_lost == 1); end();

    start("on: key exchange again, then good", 1, 2);
    firmware_auth_status = 4; send_event(46, 4, 0, 0, 9); CHECK(state().link_up && state().hold); run_ms(500);
    firmware_auth_status = 6; send_event(46, 6, 0, 0, 9); run_ms(1500); CHECK(state().link_up && !state().hold); end();

    start("on: deauth first, link down a moment later", 1, 2);
    send_event(6, 0, 7, 0, 9); run_ms(300); ap_attached = 0; send_event(16, 0, 0, 0, 9);
    run_ms(5000); CHECK(!state().link_up && state().hold_lost == 1 && !state().hold_kept); end();

    start("on: a second loss event starts the two answers again", 1, 2);
    send_event(16, 0, 0, 0, 9); run_ms(400); send_event(16, 0, 0, 0, 9); run_ms(300); CHECK(state().hold && !state().hold_kept);
    run_ms(1000); CHECK(state().link_up && !state().hold && state().hold_kept == 1); end();

    start("on: another station's deauth, scan end, same link up: nothing", 1, 2);
    send_event(6, 0, 7, 0, 3); send_event(26, 0, 0, 0, 0); send_event(16, 0, 0, 1, 9); CHECK(state().link_up && !state().hold); end();

    start("on: our own disconnect and a new join end the check", 1, 2);
    ap_attached = 0; send_event(16, 0, 0, 0, 9); CHECK(state().hold);
    command_n = 0; CHECK(!leo_wifi_session_disconnect(live) && !state().link_up && !state().hold && !state().hold_lost);
    ap_attached = 1; command_n = 0; CHECK(!leo_wifi_session_join(live, (const uint8_t *)"lab", 3, 2, pmk));
    send_event(16, 0, 0, 1, 9); send_event(0, 0, 0, 0, 9); send_event(46, 6, 0, 0, 10); run_ms(200); CHECK(state().link_up && !state().hold); end();

    start("on: before the link is up everything is as before", 1, 2);
    command_n = 0; CHECK(!leo_wifi_session_join(live, (const uint8_t *)"lab", 3, 2, pmk));
    send_event(16, 0, 0, 1, 9); send_event(0, 0, 0, 0, 9); send_event(46, 7, 0, 0, 9);
    CHECK(!state().association && !state().hold && state().association_result == -22); end();

    {
        struct leo_wifi_short k = {0}; uint64_t t = 100 * SEC; unsigned restarts = 0, at = 0, a;
        name = "short connections";
        for (a = 1; a <= 3; a++, t += 60 * SEC) { CHECK(!leo_wifi_short_links(&k, 1, a, 1, t)); CHECK(!leo_wifi_short_links(&k, 0, a, 1, t + 5 * SEC)); }
        CHECK(!leo_wifi_short_links(&k, 1, a, 1, t)); CHECK(leo_wifi_short_links(&k, 0, a, 1, t + 5 * SEC));
        CHECK(!leo_wifi_short_links(&k, 0, a, 1, t + 6 * SEC));
        memset(&k, 0, sizeof(k)); /* a long one in between starts the count again */
        for (a = 1; a <= 6; a++, t += 60 * SEC) { leo_wifi_short_links(&k, 1, a, 1, t); CHECK(!leo_wifi_short_links(&k, 0, a, 1, t + (a == 3 ? 30 : 5) * SEC)); }
        memset(&k, 0, sizeof(k)); /* our own new join or a disconnect is not counted */
        for (a = 1; a <= 20; a += 2, t += 60 * SEC) { leo_wifi_short_links(&k, 1, a, 1, t); CHECK(!leo_wifi_short_links(&k, 0, a + (a & 2) / 2, (a & 2) != 0, t + 5 * SEC)); }
        memset(&k, 0, sizeof(k)); /* a whole day of short ones, one a minute */
        for (a = 1; a <= 1440; a++, t += 60 * SEC) {
            leo_wifi_short_links(&k, 1, a, 1, t);
            if (leo_wifi_short_links(&k, 0, a, 1, t + 5 * SEC)) { CHECK(!restarts || a - at >= 30); restarts++; at = a; }
        }
        CHECK(restarts == 6);
        puts("ok  radio restart: 4 short ones, 30 minutes apart, 6 a boot, long / own ones not counted");
    }
    return 0;
}
