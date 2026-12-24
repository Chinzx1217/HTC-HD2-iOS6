// The patched IOS6LeoButtons.h, IOS6LeoButtonWire.h and the lines of pollButtons() that apply.py changes, with a made-up key matrix.
#include <cstdio>
#include <cstdint>
#include <cstring>
#include <string>
#include <vector>
#include "IOS6LeoButtons.h"
#include "IOS6LeoButtonWire.h"
#include "leo_winkey.h"
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s\n", __LINE__, #x); bad = 1; } } while (0)
static int bad;

static uint32_t reg[4][0x400];
static uint32_t down;                        // bit = matrix position (column * 3 + row), bit 16 = the second power input
static uint32_t rd(void *, uint32_t region, uint32_t off)
{
    if (region == 3 && off == 0xc20) {
        uint32_t in = 7U << 24, out = reg[3][0xc00 / 4];
        static const unsigned pins[3] = {33, 32, 31};
        for (unsigned c = 0; c < 3; c++)
            if (!(out & (1U << (pins[c] - 16))))
                for (unsigned r = 0; r < 3; r++)
                    if (down & (1U << (c * 3 + r))) in &= ~(1U << (26 - r));
        return in;
    }
    if (region == 2 && off == 0x858) return down & 0x10000 ? 0 : 1U << 26;
    return reg[region][off / 4];
}
static void wr(void *, uint32_t region, uint32_t off, uint32_t v) { reg[region][off / 4] = v; }
static int wait_us(void *, uint32_t) { return 1; }
static int mapped(void *) { return 1; }

static LeoButtonsState buttonState;
static LeoButtonFIFO buttonFIFO;
static std::vector<std::string> told;
static uint64_t now_ms = 1000;
static bool opened = true;
static uint32_t leoRingerOn = 1;
static uint64_t leoWinSince; static bool leoWinHeld;
static volatile uint32_t leoWinPresses, leoWinHolds, leoRingerWish;
static uint64_t getRegistryEntryID() { return 77; }
static void messageClients(uint32_t m, void *, int) { told.push_back(m == LEO_WINKEY_DOWN ? "down" : m == LEO_WINKEY_HELD ? "held" : m == LEO_WINKEY_UP ? "up" : "?"); }

static void poll()                           // the order of pollButtons()
{
    now_ms += 20;
    uint64_t sampledNs = now_ms * 1000000ULL, buttonSampleAbsolute = sampledNs;
    uint32_t mask = buttonState.stable, oldKeys = mask, winTold = 0;
    if (leo_buttons_poll(&buttonState, sampledNs, &mask)) {
#include "winkey_part.inc"
        if (opened) (void)leo_button_capture(&buttonFIFO, mask & 15U, buttonSampleAbsolute, getRegistryEntryID());
#include "ringer_part.inc"
    }
    LeoButtonPacket p;
    while (leo_button_peek(&buttonFIFO, &p)) {
        char s[40]; snprintf(s, sizeof s, "%u/%x=%u", p.page, p.usage, p.down); told.push_back(s); leo_button_pop(&buttonFIFO);
    }
    if (winTold) messageClients(winTold, 0, 0);
}
static std::string during(uint32_t keys, int ms)
{
    down = keys; told.clear();
    for (int i = 0; i < ms; i += 20) poll();
    std::string s; for (auto &t : told) s += (s.empty() ? "" : " ") + t;
    return s;
}

int main()
{
    LeoButtonsIO io = {0, rd, wr, wait_us, mapped};
    CHECK(leo_buttons_init(&buttonState, &io));
    CHECK(during(0, 200) == "");
    const uint32_t win = 1U << 3;
    // the other keys, as before
    struct { uint32_t key; const char *on, *off; } const old[] = {{1U << 0, "12/e9=1", "12/e9=0"}, {1U << 1, "12/ea=1", "12/ea=0"}, {1U << 5, "12/30=1", "12/30=0"},
        {0x10000, "12/30=1", "12/30=0"}, {1U << 7, "12/40=1", "12/40=0"}, {1U << 4, "", ""}, {1U << 6, "", ""}, {1U << 2, "", ""}, {1U << 8, "", ""}};
    for (auto &k : old) { CHECK(during(k.key, 1000) == k.on); CHECK(during(0, 200) == k.off); }
    CHECK(during(1U << 4, 100) == "" && (buttonState.stable == 32U)); during(0, 100);
    CHECK(during(1U << 6, 100) == "" && (buttonState.stable == 64U)); during(0, 100);
    CHECK(leoWinPresses == 0);
    // the Windows key
    CHECK(during(win, 200) == "down" && buttonState.stable == 128U); CHECK(during(0, 200) == "up");
    CHECK(during(win, 460) == "down"); CHECK(during(0, 200) == "up");
    CHECK(during(win, 3000) == "down held"); CHECK(during(0, 200) == "up");
    CHECK(during(win, 100) == "down"); CHECK(during(0, 40) == "up");           // the time starts again
    CHECK(leoWinPresses == 4 && leoWinHolds == 1);
    // together with others: Home + power (the screenshot of Apple) and the Windows key never touch each other
    CHECK(during(win | 1U << 7, 200) == "12/40=1 down"); CHECK(during(win, 200) == "12/40=0"); CHECK(during(win | 1U << 7, 400) == "12/40=1 held");
    CHECK(during(0, 200) == "12/40=0 up");
    CHECK(during(1U << 7 | 0x10000, 200) == "12/40=1 12/30=1"); CHECK(during(0, 200) == "12/40=0 12/30=0");
    CHECK(leoWinPresses == 5);
    // the ringer: by us, with the green key's own packet
    leoRingerWish = 1; CHECK(during(0, 100) == "11/2e=0" && leoRingerOn == 0 && !leoRingerWish);
    leoRingerWish = 1; CHECK(during(0, 100) == "11/2e=1" && leoRingerOn == 1);
    opened = false; leoRingerWish = 1; CHECK(during(0, 100) == "" && leoRingerWish); opened = true; CHECK(during(0, 100) == "11/2e=0");
    printf(bad ? "keys: FAILED\n" : "keys: OK\n");
    return bad;
}
