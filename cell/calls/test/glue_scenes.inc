// Put into a copy of W\cell\modem\cell_test.cpp by check.py: calls and messages over the same made-up shared memory, beside a running data connection.
static unsigned voiceAsked, voiceMutedNow; extern "C" void ios6leo_voice_want(int on, unsigned, unsigned muted, unsigned) { voiceAsked = on; voiceMutedNow = muted; }
extern "C" unsigned ios6leo_voice_now(unsigned *) { return voiceAsked ? LEO_CALL_VOICE_ON : LEO_CALL_VOICE_OFF; }
static void ctype(const char *s) { ios6leo_call_command(s, emit); }
static struct leo_call_state calls() { struct leo_call_state s; ios6leo_call_state(&s); return s; }
static int corder(unsigned key, unsigned value = 0, const char *number = "") { static struct leo_call_set s; memset(&s, 0, sizeof s); s.version = 1; s.key = key; s.value = value; strcpy(s.number, number); return ios6leo_call_set(&s); }
static const char MESSAGE[] = "00040491214300006221215103042302C834";
static int call_scene()
{
    static struct leo_cell_net net = {&given, net_link, net_input};
    size_t n = all.size(); OK(!calls().ready); run(200); OK(all.size() == n && !calls().call[0].state);              // not asked to watch: silent, and strangers' +CLIP lines are no call
    OK(!ios6leo_cell_attach(&net)); type(" apn test.apn-1 user secret"); type(" data on"); run(30); OK(look().link == LEO_CELL_LINK_UP); unsigned count = look().link_count;
    ctype(" watch on"); run(8); OK(calls().ready == LEO_CALL_READY && calls().sms_total == 20);
    in(1, [] { calls_.ring("+0123456789012"); }); in(3, [] { OK(calls().call[0].state == LEO_CALL_INCOMING && !strcmp(calls().call[0].number, "+0123456789012") && !voiceAsked); ctype(""); corder(LEO_CALL_ANSWER); });
    in(6, [] { OK(calls().call[0].state == LEO_CALL_ACTIVE && voiceAsked && calls().voice == LEO_CALL_VOICE_ON); corder(LEO_CALL_MUTE, 1); }); in(7.5, [] { OK(voiceMutedNow == 1); ctype(""); });
    in(9, [] { calls_.drop(-1); calls_.line("NO CARRIER"); }); in(12, [] { OK(calls().call[0].state == LEO_CALL_ENDED && !voiceAsked); }); run(20);
    OK(!calls().call[0].state && !calls().muted); OK(look().link == LEO_CELL_LINK_UP && look().link_count == count);   // the data connection is untouched
    OK(corder(LEO_CALL_DIAL, 0, "0123456789") == -1); ctype(" allow"); OK(corder(LEO_CALL_DIAL, 0, "0123456789") == -1); ctype(" allow yes"); OK(!corder(LEO_CALL_DIAL, 0, "0123456789"));
    in(1, [] { OK(voiceAsked); }); in(12, [] { OK(calls().call[0].state == LEO_CALL_ACTIVE); type(" "); ctype(" hang"); }); run(20); OK(calls_.dialled == 1 && calls_.calls.empty() && !voiceAsked);
    calls_.message(4, MESSAGE); run(3); { auto s = calls(); OK(s.sms_serial && s.sms.index == 4); OK(!corder(LEO_CALL_SMS_TAKEN, s.sms_serial)); OK(!calls().sms_serial); }
    static struct leo_call_set m; memset(&m, 0, sizeof m); m.version = 1; m.key = LEO_CALL_SMS_SEND; m.value = 1; static const unsigned char pdu[] = {0, 1, 0, 4, 0x81, 0x21, 0x43, 0, 0, 2, 0xc8, 0x34}; m.part[0].bytes = sizeof pdu; memcpy(m.part[0].pdu, pdu, sizeof pdu);
    OK(ios6leo_call_set(&m) == -1); ctype(" allow yes"); OK(!ios6leo_call_set(&m)); run(8); OK(calls().send == LEO_SMS_SEND_DONE && calls_.sentPdus.size() == 1 && calls_.sentPdus[0] == "00010004812143000002C834");
    OK(look().link == LEO_CELL_LINK_UP && look().link_count == count); online = false; line("NO CARRIER"); run(1.5); OK(look().link == LEO_CELL_LINK_WAITING); run(40); OK(look().link == LEO_CELL_LINK_UP);
    ctype(" watch off"); run(5); n = all.size(); calls_.message(5, MESSAGE); run(30); for (; n < all.size(); n++) OK(all[n].find("CM") == S::npos && all[n] != "AT+CLCC"); OK(!calls().ready);
    if (getenv("V")) puts(outText.c_str());
    secrets(outText); secrets(console);
    puts(bad ? "FAILED" : "PASSED"); return bad;
}
