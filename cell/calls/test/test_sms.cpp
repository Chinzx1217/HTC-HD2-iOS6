// leo_sms.h: known PDUs of the standard's own kind, both directions, every length around the borders, damaged input.
#include "../leo_sms.h"
#include "modem_model.h"
#include <windows.h>
static int bad;
#define OK(x) do { if (!(x)) { printf("FAIL line %d: %s\n", __LINE__, #x); bad = 1; } } while (0)
static std::vector<unsigned char> raw(const S &h) { std::vector<unsigned char> b; for (size_t i = 0; i < h.size(); i += 2) b.push_back((unsigned char)strtoul(h.substr(i, 2).c_str(), 0, 16)); return b; }
static struct leo_sms_in m;
static int read(const S &h) { auto b = raw(h); return leo_sms_deliver(b.data(), (unsigned)b.size(), &m); }
static S hexOf(const struct leo_sms_out &o) { S s; for (int i = 0; i < o.bytes; i++) s += hex2(o.pdu[i]); return s; }
// a SUBMIT seen as the DELIVER that the other phone gets
static S turned(const struct leo_sms_out &o, S from)
{
    S h = hexOf(o); size_t at = 6, digits = strtoul(h.substr(at, 2).c_str(), 0, 16), addr = 4 + (digits + 1) / 2 * 2; S rest = h.substr(at + addr);
    unsigned first = (unsigned)strtoul(h.substr(2, 2).c_str(), 0, 16);
    return S("00") + hex2((first & 0x40) | 4) + address(from) + rest.substr(0, 4) + "62212151030423" + rest.substr(4);
}
static void round(const S &text, int parts)
{
    static struct leo_sms_out o[LEO_SMS_PARTS]; static struct leo_sms_join j; memset(&j, 0, sizeof j);
    int n = leo_sms_submit("+15550100", text.c_str(), 77, o); if (n != parts) { printf("FAIL %d parts, wanted %d\n", n, parts); bad = 1; return; }
    for (int i = 0; i < n; i++) { int octets = (int)o[i].bytes - 1; if (octets > 164) { printf("FAIL too long %d\n", octets); bad = 1; } }
    static char all[LEO_SMS_MOST * LEO_SMS_TEXT];
    if (n == 1) { OK(read(turned(o[0], "+15550101")) == 1); OK(m.parts == 1); OK(text == m.text); return; }
    int whole = 0, s = -1;
    for (int k = n; k--;) { int i = (k * 5 + 2) % n; if (n % 5 == 0) i = k; OK(read(turned(o[i], "+15550101")) == 1); OK(m.parts == n && m.part == i + 1 && m.ref == 77); OK(!whole); s = leo_sms_add(&j, &m, 10 + i, 100, &whole); }
    OK(whole && s >= 0); leo_sms_joined(&j, s, all, sizeof all, 1); OK(text == all);
}
static S times(const char *s, int n) { S r; while (n--) r += s; return r; }
int main()
{
    static struct leo_sms_out o[LEO_SMS_PARTS];
    // "hellohello" in 7 bits is the example found in every description of the format: E8329BFD4697D9EC37
    OK(leo_sms_submit("+15550100", "hellohello", 1, o) == 1); OK(hexOf(o[0]) == "000100089151551000" "0000" "0A" "E8329BFD4697D9EC37");
    OK(leo_sms_submit("12345", "\xe4\xbd\xa0", 1, o) == 1); OK(hexOf(o[0]) == "00010005812143F50008024F60");
    OK(read("07911326040000F0" "04" "0B911346610089F6" "0000" "208062917314080CC8F71D14969741F977FD07") == 1);     // the well-known "How are you?"
    OK(S(m.text) == "How are you?" && S(m.from) == "+31641600986" && m.year == 2002 && m.month == 8 && m.day == 26 && m.hour == 19 && m.minute == 37 && m.second == 41 && m.zone == 0);
    // borders
    round(times("a", 160), 1); round(times("a", 161), 2); round(times("a", 306), 2); round(times("a", 307), 3); round(times("a", 918), 6);
    round(times("\xe2\x82\xac", 80), 1); round(times("\xe2\x82\xac", 81), 2); round("a" + times("\xe2\x82\xac", 100), 2);    // € takes two places and is not cut
    round(times("\xe4\xbd\xa0", 70), 1); round(times("\xe4\xbd\xa0", 71), 2); round(times("\xe5\xa5\xbd", 134), 2); round(times("\xe5\xa5\xbd", 135), 3); round(times("\xe5\xa5\xbd", 402), 6);
    round("a" + times("\xf0\x9f\x98\x80", 50), 2); round(times("\xf0\x9f\x98\x80", 35), 1); round(times("\xf0\x9f\x98\x80", 36), 2);  // emoji: pairs stay together
    round("\xe4\xbd\xa0\xe5\xa5\xbd, HD2! \xe7\xb9\x81\xe9\xab\x94\xe4\xb8\xad\xe6\x96\x87 \xe3\x81\x93\xe3\x82\x93\xe3\x81\xab\xe3\x81\xa1\xe3\x81\xaf\nABC", 1);
    { S every; for (int i = 0; i < 128; i++) if (leo_sms_gsm[i] && leo_sms_gsm[i] != '\r') { char t[8]; t[leo_sms_put(t, 0, sizeof t, leo_sms_gsm[i])] = 0; every += t; } round(every + "^{}\\[~]|", 1); }
    for (int n = 1; n < 400; n++) { S t; for (int i = 0; i < n; i++) t += (char)('a' + (i * 7 + n) % 26); round(t, n <= 160 ? 1 : (n + 152) / 153); }
    // refused
    OK(leo_sms_submit("", "x", 1, o) == LEO_SMS_E_NUMBER); OK(leo_sms_submit("+", "x", 1, o) == LEO_SMS_E_NUMBER); OK(leo_sms_submit("12a", "x", 1, o) == LEO_SMS_E_NUMBER); OK(leo_sms_submit("123456789012345678901", "x", 1, o) == LEO_SMS_E_NUMBER);
    OK(leo_sms_submit("1", "", 1, o) == LEO_SMS_E_EMPTY); OK(leo_sms_submit("1", times("a", 919).c_str(), 1, o) == LEO_SMS_E_LONG); OK(leo_sms_submit("1", "\xff", 1, o) == LEO_SMS_E_TEXT); OK(leo_sms_submit("1", "\xed\xa0\x80", 1, o) == LEO_SMS_E_TEXT);
    unsigned left; int wide; OK(leo_sms_size("abc", &wide, &left) == 1 && !wide && left == 157); OK(leo_sms_size("\xe4\xbd\xa0", &wide, &left) == 1 && wide && left == 69); OK(leo_sms_size(times("a", 161).c_str(), &wide, &left) == 2 && left == 145);
    // received
    OK(read(deliver16("+15550102", u"\u4f60\u597d", "050003090201")) == 1 && m.parts == 2 && m.part == 1 && m.ref == 9 && S(m.text) == "\xe4\xbd\xa0\xe5\xa5\xbd"); OK(m.year == 2026 && m.month == 12 && m.day == 12 && m.hour == 15 && m.minute == 30 && m.second == 40 && m.zone == 480);
    OK(read(deliver16("+15550102", u"x", "06080412340302")) == 1 && m.ref == 0x1234 && m.parts == 3 && m.part == 2);          // 16-bit number
    OK(read(deliver16("10086", u"x", "050003090205")) == 1 && m.parts == 1);                                                // part 5 of 2: nonsense, shown alone
    OK(read(deliver16("10086", u"x", "0605040B8423F0")) == 1 && m.data && !m.text[0] && S(m.from) == "10086");                 // for a port
    OK(read(deliver16("10086", u"\xd83d")) == 1 && S(m.text) == "\xef\xbf\xbd"); OK(read(deliver7("10086", {0x1b, 0x65, 0x1b, 0x14, 0x1b, 0x7f, 'a'})) == 1 && S(m.text) == "\xe2\x82\xac^\xc3\xa0" "a");
    OK(read(deliver7("10086", {'h', 'i'}, "", "10")) == 1 && S(m.text) == "hi"); OK(read(deliver7("10086", {'h', 'i'}, "", "04")) == 1 && m.data); OK(read(deliver7("10086", {'h', 'i'}, "", "F0")) == 1 && S(m.text) == "hi"); OK(read(deliver7("10086", {'h', 'i'}, "", "C8")) == 1 && S(m.text) == "hi");
    { S n = deliver7("1", {'h', 'i'}); n.replace(4, 6, "0BD0C8329BFD6603"); OK(read(n) == 1); S who = m.from; OK(who.rfind("Hello", 0) == 0); }  // a name as the sender
    { S z = deliver7("10086", {'x'}); size_t p = z.find("62212151030423"); z.replace(p, 14, "6221215103042B"); OK(read(z) == 1 && m.zone == -480); z.replace(p, 14, "FFFFFFFFFFFFFF"); OK(read(z) == 1 && !m.year && S(m.text) == "x"); }
    { S z = deliver7("10086", {'x'}); size_t p = z.find("0000622"); z.replace(p, 2, "40"); OK(read(z) == 1 && m.silent); }
    OK(read("0006" "00") == 0); OK(read("00" "01" "000B911346") == 0); OK(read("") == 0);
    // damage: whatever comes, nothing outside the buffers is touched (the input ends at a page that cannot be read, guard words around the output)
    unsigned char *page = (unsigned char *)VirtualAlloc(0, 8192, MEM_COMMIT | MEM_RESERVE, PAGE_READWRITE); DWORD old; VirtualProtect(page + 4096, 4096, PAGE_NOACCESS, &old);
    srand(5); unsigned taken = 0; S base[3] = {deliver16("+15550102", u"\u4f60\u597d\xd83d\xde00", "050003090201"), deliver7("+15550102", std::vector<int>(150, 0x1b), "06080412340302"), "07911326040000F0040B911346610089F60000208062917314080CC8F71D14969741F977FD07"};
    for (int i = 0; i < 400000; i++) { auto b = raw(base[i % 3]); for (int k = rand() % 5; k >= 0; k--) b[rand() % b.size()] = (unsigned char)rand(); size_t n = rand() % 3 ? b.size() : rand() % b.size(); unsigned char *exact = page + 4096 - n; if (n) memcpy(exact, b.data(), n); struct { unsigned a; struct leo_sms_in m; unsigned b; } g; g.a = g.b = 0x5a5a5a5a; taken += (unsigned)leo_sms_deliver(exact, (unsigned)n, &g.m); if (g.a != 0x5a5a5a5a || g.b != 0x5a5a5a5a || strnlen(g.m.text, LEO_SMS_TEXT) == LEO_SMS_TEXT || strnlen(g.m.from, LEO_SMS_FROM) == LEO_SMS_FROM || !g.m.parts || !g.m.part || g.m.part > g.m.parts) { puts("FAIL damaged input"); return 1; } }
    OK(taken > 1000);
    // joining: twice the same part, a missing one, too many at once
    static struct leo_sms_join j; int whole, s; static char all[LEO_SMS_MOST * LEO_SMS_TEXT];
    read(deliver16("1", u"A", "050003010301")); s = leo_sms_add(&j, &m, 1, 5, &whole); OK(s >= 0 && !whole); OK(leo_sms_add(&j, &m, 1, 5, &whole) == s && !whole); read(deliver16("1", u"C", "050003010303")); leo_sms_add(&j, &m, 3, 6, &whole); OK(!whole); leo_sms_joined(&j, s, all, sizeof all, 0); OK(S(all) == "A\xe2\x80\xa6" "C");
    read(deliver16("2", u"B", "050003010302")); OK(leo_sms_add(&j, &m, 2, 6, &whole) != s && !whole);                          // same number of the message, another sender
    read(deliver16("1", u"B", "050003010302")); OK(leo_sms_add(&j, &m, 2, 7, &whole) == s && whole); leo_sms_joined(&j, s, all, sizeof all, 1); OK(S(all) == "ABC"); { char five[5]; j.slot[s].have = 14; leo_sms_joined(&j, s, five, 5, 1); OK(S(five) == "ABC"); }
    for (int i = 0; i < 9; i++) { read(deliver16("3", u"A", "050003" + hex2(20 + i) + "0201")); OK(leo_sms_add(&j, &m, 1, 10 + i, &whole) >= 0); }
    read(deliver16("3", u"A", "0500030A0B01")); OK(leo_sms_add(&j, &m, 1, 1, &whole) == -1);                                    // 11 parts: alone
    puts(bad ? "FAILED" : "PASSED"); return bad;
}
