    /* The phone's own order of events on 24-12: LINK down every 3.3 s, whatever the link does. */
    start("phone log: false link down every 3.3 s, the link stays", 1, 2);
    for (unsigned i = 0; i < 40; i++) { send_event(16, 0, 0, 0, 9); run_ms(3300); CHECK(state().link_up && !state().hold); }
    CHECK(state().hold_kept == 40 && !state().hold_lost); end();

    start("phone log: without the check every one ends the link", 0, 2);
    send_event(16, 0, 0, 0, 9); CHECK(!state().link_up); end();

    for (int on = 0; on <= 1; on++) {
        start(on ? "phone log: link down in the middle of a join, joined all the same" : "phone log: the same with leo_wifi_hold=0, join lost", on, 2);
        command_n = 0; CHECK(!leo_wifi_session_join(live, (const uint8_t *)"lab", 3, 2, pmk));
        send_event(16, 0, 0, 0, 9); send_event(16, 0, 0, 1, 9); send_event(0, 0, 0, 0, 9); send_event(46, 6, 0, 0, 10);
        run_ms(300); CHECK(state().link_up == (unsigned)on && state().association == (unsigned)on); end();
    }
    start("a join that is really refused still ends at once", 1, 2);
    command_n = 0; CHECK(!leo_wifi_session_join(live, (const uint8_t *)"lab", 3, 2, pmk));
    send_event(0, 1, 0, 0, 9); CHECK(!state().association && state().association_result == -22); end();
    start("a join that only gets link down ends after 30 s", 1, 2);
    command_n = 0; CHECK(!leo_wifi_session_join(live, (const uint8_t *)"lab", 3, 2, pmk));
    for (unsigned i = 0; i < 9; i++) { send_event(16, 0, 0, 0, 9); run_ms(3000); } CHECK(state().association);
    run_ms(4000); CHECK(!state().association && state().association_result == -2); end();
    start("link down after this join's link up still ends the join", 1, 2);
    command_n = 0; CHECK(!leo_wifi_session_join(live, (const uint8_t *)"lab", 3, 2, pmk));
    send_event(16, 0, 0, 1, 9); send_event(16, 0, 0, 0, 9); CHECK(!state().association); end();
    {
        struct leo_wifi_short k = {0}; uint64_t t = 100 * SEC, last = 0; unsigned restarts = 0, a = 1, kept, tx;
        name = "short connections";
        CHECK(!leo_wifi_short_links(&k, 1, a, 1, t)); CHECK(!leo_wifi_short_links(&k, 0, a, 1, t + 5 * SEC)); a = 2; t += 60 * SEC;
        CHECK(!leo_wifi_short_links(&k, 1, a, 1, t)); CHECK(leo_wifi_short_links(&k, 0, a, 1, t + 5 * SEC));
        CHECK(!leo_wifi_short_links(&k, 0, a, 1, t + 6 * SEC));
        memset(&k, 0, sizeof(k)); /* every second one is long: never */
        for (a = 1; a <= 20; a++, t += 60 * SEC) { leo_wifi_short_links(&k, 1, a, 1, t); CHECK(!leo_wifi_short_links(&k, 0, a, 1, t + ((a & 1) ? 30 : 5) * SEC)); }
        memset(&k, 0, sizeof(k)); /* two days of short ones, one a minute */
        for (a = 1; a <= 2880; a++, t += 60 * SEC) {
            leo_wifi_short_links(&k, 1, a, 1, t);
            if (leo_wifi_short_links(&k, 0, a, 1, t + 5 * SEC)) { CHECK(!restarts || t - last >= 1800 * SEC); restarts++; last = t; }
        }
        CHECK(restarts == 48);
        name = "false link-down events";
        memset(&k, 0, sizeof(k)); CHECK(!leo_wifi_false_downs(&k, 0, 0, 0, t));
        for (kept = 1; kept <= 4; kept++, t += 3 * SEC) CHECK(!leo_wifi_false_downs(&k, 1, kept, 3, t));
        CHECK(leo_wifi_false_downs(&k, 1, 5, 3, t)); /* the fifth, about 15 s after the first */
        for (kept = 5; kept <= 500; kept++, t += 3 * SEC) CHECK(!leo_wifi_false_downs(&k, 1, kept, 3, t)); /* 25 minutes: not again */
        memset(&k, 0, sizeof(k)); CHECK(!leo_wifi_false_downs(&k, 0, 0, 0, t)); /* a link in use is left alone */
        for (kept = 1, tx = 0; kept <= 400; kept++, t += 3 * SEC, tx += 30) CHECK(!leo_wifi_false_downs(&k, 1, kept, 30 + tx, t));
        memset(&k, 0, sizeof(k)); CHECK(!leo_wifi_false_downs(&k, 0, 0, 0, t)); /* one real check now and then: never */
        for (kept = 1; kept <= 100; kept++, t += 20 * SEC) CHECK(!leo_wifi_false_downs(&k, 1, kept, 0, t));
        memset(&k, 0, sizeof(k)); k.kept = 90; k.kept_at = t; /* a new radio session counts from 0 */
        CHECK(!leo_wifi_false_downs(&k, 1, 0, 0, t + SEC) && k.kept == 0);
        puts("ok  chip restart: 2 short links or 5 false events, 30 minutes apart, 48 a boot, not on a link in use");
    }
    return 0;
}
