/* The policy of leo_wifi_lock.h driving the real leo_wifi_sdio.c behind the firmware stand-in. worker() repeats the order
 * of live() in IOS6LeoWiFiController.cpp by hand (step, join, poll, qualify); it is not that file itself. */
/* CUT: check.py puts the helpers of hold_test.c here */
#include "leo_wifi_lock.h"
static struct leo_wifi_lock K;
static unsigned dark, always_on, cable, sound, asked, sends, leaves, joins, reachable, waiting;
static uint64_t next_join, left_at, joined_at;
static unsigned attempts;
static uint32_t tx;

static void fresh(const char *n)
{
    memset(&K, 0, sizeof(K)); dark = always_on = cable = sound = asked = sends = leaves = joins = attempts = waiting = 0; tx = 0;
    reachable = 1; next_join = 0; start(n, 1, 2); leo_wifi_lock_begin(&K, S.ns);
}
static void light(unsigned on) { if (dark && on) { attempts = 0; next_join = 0; } dark = !on; }
static void pass(void)
{
    struct leo_wifi_session_stats s = state();
    if (sends) tx += sends; /* frames sent in this pass */
    struct leo_wifi_lock_in in = {S.ns, dark, always_on, cable, sound, s.link_up, tx, 1, s.hold || waiting, asked};
    command_n = 0;
    if (leo_wifi_lock_step(&K, &in)) {
        CHECK(!leo_wifi_session_disconnect(live)); leaves++; left_at = S.ns; CHECK(!state().link_up); ap_attached = 0;
    }
    s = state();
    if (asked || (!s.link_up && !s.association && S.ns >= next_join && leo_wifi_lock_may_join(&K))) {
        CHECK(!leo_wifi_session_join(live, (const uint8_t *)"lab", 3, 2, pmk)); joins++; attempts++;
        next_join = S.ns + (dark ? leo_wifi_lock_pause(&K) : (attempts < 3 ? 10 : 60) * SEC);
        if (reachable) {
            ap_attached = 1; send_event(16, 0, 0, 1, 9); send_event(0, 0, 0, 0, 9); send_event(46, 6, 0, 0, 10);
        } else send_event(0, 3, 0, 0, 9); /* no such network */
    }
    asked = 0;
    CHECK(leo_wifi_session_poll(live, 8, 1000000U) >= 0); CHECK(leo_wifi_session_qualify(live, 2000000U) >= 0);
    if (state().link_up && !s.link_up) joined_at = S.ns;
}
static void go(unsigned ms, unsigned per_second)
{
    uint64_t end = S.ns + ms * 1000000ULL, next = S.ns;
    while (S.ns < end) {
        sends = 0; if (S.ns >= next) { sends = per_second; next += SEC; }
        pass(); S.ns += dark ? 60000000ULL : 20000000ULL;
    }
}

int main(void)
{
    uint64_t t;
    for (unsigned i = 0; i < 32; i++) pmk[i] = (uint8_t)(i * 7U);

    fresh("lock: left once after 30 s, quiet for 8 hours, joined at screen on");
    go(5000, 0); light(0); go(29000, 0); CHECK(!leaves && state().link_up);
    go(2000, 0); CHECK(leaves == 1 && !state().link_up);
    go(8 * 3600 * 1000, 0); CHECK(leaves == 1 && joins == 0 && !state().link_up);
    light(1); t = S.ns; go(1000, 0); CHECK(joins == 1 && state().link_up && joined_at - t < SEC / 2);
    go(60000, 0); CHECK(joins == 1 && leaves == 1); end();

    fresh("lock: 200 quick locks, the link is not touched");
    for (unsigned i = 0; i < 200; i++) { light(0); go(100 + i * 100, 0); light(1); go(100 + (i % 7) * 100, 0); }
    CHECK(!leaves && !joins && state().link_up); end();

    fresh("lock: 100 long locks, one leave and one join each");
    for (unsigned i = 0; i < 100; i++) { light(0); go(30500 + i * 50, 0); light(1); go(400, 0); }
    CHECK(leaves == 100 && joins == 100 && state().link_up); end();

    fresh("lock: screen on for one pass only, and at the moment of leaving");
    light(0); go(31000, 0); CHECK(leaves == 1); light(1); pass(); CHECK(joins == 1); light(0); go(29000, 0); CHECK(leaves == 1);
    go(3000, 0); CHECK(leaves == 2 && !state().link_up); light(1); go(1000, 0); CHECK(state().link_up); end();

    fresh("lock: cable in, stays; pulled out, leaves 30 s later");
    cable = 1; light(0); go(3600000, 0); CHECK(!leaves); cable = 0; go(29000, 0); CHECK(!leaves); go(2000, 0); CHECK(leaves == 1);
    cable = 1; go(600000, 0); CHECK(!joins); end();

    fresh("lock: a download in the dark is finished first");
    light(0); go(600000, 20); CHECK(!leaves && state().link_up); go(50000, 0); CHECK(!leaves); go(25000, 0); CHECK(leaves == 1); end();

    fresh("lock: a few idle frames do not keep it");
    light(0); sends = 0; for (unsigned i = 0; i < 9; i++) { go(4900, 0); go(100, 1); } CHECK(leaves == 1); end();

    fresh("lock: streamed sound with 2 minutes between loads stays, local sound does not");
    sound = 1; light(0); for (unsigned i = 0; i < 20; i++) { go(15000, 20); go(120000, 0); } CHECK(!leaves);
    go(120000, 0); CHECK(leaves == 1); light(1); go(1000, 0); go(400000, 0); light(0); go(31000, 0); CHECK(leaves == 2); end();

    fresh("always on: stays a night, also with false link-down events");
    always_on = 1; light(0); go(3600000, 0); for (unsigned i = 0; i < 200; i++) { send_event(16, 0, 0, 0, 9); go(3300, 0); }
    CHECK(!leaves && !joins && state().link_up); end();

    fresh("always on: network gone for 8 hours, few attempts, joined when it is back");
    always_on = 1; light(0); go(400000, 0); reachable = 0; ap_attached = 0; send_event(6, 0, 7, 0, 9);
    go(8 * 3600 * 1000, 0); CHECK(!state().link_up && joins >= 30 && joins <= 45);
    reachable = 1; go(901000, 0); CHECK(state().link_up && !leaves); end();

    fresh("always on: switched on while away joins, switched off leaves after 30 s");
    light(0); go(31000, 0); CHECK(leaves == 1); always_on = 1; next_join = 0; go(1000, 0); CHECK(joins == 1 && state().link_up);
    always_on = 0; go(29000, 0); CHECK(leaves == 1); go(3000, 0); CHECK(leaves == 2); end();

    fresh("lock: network gone, then dark: attempts stop; back at screen on");
    reachable = 0; ap_attached = 0; send_event(6, 0, 7, 0, 9); go(5000, 0); light(0); go(40000, 0); t = joins;
    go(3600000, 0); CHECK(joins == t && leaves == 1); reachable = 1; light(1); go(1000, 0); CHECK(joins == t + 1 && state().link_up); end();

    fresh("lock: a check of the link runs, it is left only afterwards");
    light(0); go(29000, 0); ap_attached = 0; send_event(16, 0, 0, 0, 9); go(1500, 0); CHECK(state().hold && !leaves);
    ap_attached = 1; go(3000, 0); CHECK(!state().hold && leaves == 1); end();

    fresh("lock: events that arrive after leaving change nothing");
    light(0); go(31000, 0); CHECK(leaves == 1); for (unsigned i = 0; i < 50; i++) { send_event(16, 0, 0, 0, 9); go(3300, 0); }
    send_event(16, 0, 0, 1, 9); go(5000, 0); CHECK(!state().link_up && !joins && !state().fault); light(1); go(1000, 0); CHECK(state().link_up); end();

    fresh("lock: an asked join in the dark is done, left again 30 s later");
    light(0); go(31000, 0); asked = 1; pass(); go(1000, 0); CHECK(joins == 1 && state().link_up); go(28000, 0); CHECK(leaves == 1);
    go(3000, 0); CHECK(leaves == 2); end();
    return 0;
}
