// PC test of IOS6LeoCameraTest.h with the camera models of next4. check.py puts this in the place of the old main.
static uint8_t card[8192][512]; static uint32_t cardSectors = 8192; static bool cardBad; static unsigned cardWrites, cardReads; static uint32_t lastWrite;
extern "C" int ios6leo_save_io(unsigned op, uint32_t sector, uint8_t *b, uint32_t *n) {
 *n = cardSectors; if (!cardSectors) return -1; if (op == 0) return 0; if (sector >= cardSectors) return -1;
 if (op == 1) { ++cardReads; memcpy(b, card[sector], 512); return 0; }
 if (cardBad) return -2; ++cardWrites; lastWrite = sector; memcpy(card[sector], b, 512); return 0; }
static int dark; extern "C" int ios6leo_display_is_dark(void) { return dark; }
typedef int kern_return_t, integer_t, wait_result_t; typedef void *thread_t; typedef void (*thread_continue_t)(void *, wait_result_t);
#define THREAD_NULL 0
#define KERN_SUCCESS 0
enum { IOS6_LEO_BACKGROUND_THREAD_PRIORITY = 31 };
static thread_continue_t waiting; static bool noThread;
static int kernel_thread_start_priority(thread_continue_t f, void *, int, thread_t *) { if (noThread) return 1; waiting = f; return 0; }
static void thread_deallocate(thread_t) {} static void thread_terminate_self() {}
#include "IOS6LeoCameraTest.h"
static leo_camtest_state S;
static void look() { ios6leo_camtest_state(&S); }
static bool run(unsigned v) { if (ios6leo_camtest_set(LEO_CK_START, v)) return false; look(); CHECK(S.result == LEO_CR_RUNS && S.step == (v & 15)); CHECK(ios6leo_camtest_set(LEO_CK_START, 1) == -1);
 CHECK(waiting); auto f = waiting; waiting = 0; f(0, 0); look(); if (!camStuck) quiet(); CHECK(!camTaker && !camTestTaker && !camBusy && !ctBusy); return true; }
static leo_camtest_record *rec() { return (leo_camtest_record *)card[8189]; }
static void restart() { ctBusy = ctCard = 0; ctLeave = ctRestart = false; ctStep = ctResult = ctWhy = ctPassed = ctGood = ctWhole = ctTried = ctEdge = 0; memset(&ctRecord, 0, sizeof ctRecord);
 camFound = camStuck = false; camEdges = -1; waiting = 0; for (auto &c : clockOn) c.second = false; camClocks = 0; vfeTouches = 0; }
int main(int argc, char **argv) {
 std::string m = argc > 1 ? argv[1] : "";
 leoAuxBusOwner = new IOHIDEventService(); leoAuxBusOwner->lock = new IOLock(); leoAuxBusOwner->previousDown = false;
 LeoTouchState &s = leoAuxBusOwner->state; memset(&s, 0, sizeof(s)); s.io = LeoTouchIO{0, rdReg, wrReg, now, delayUs, 4096, 0}; s.ready = 1; gpio[0x858 / 4] = ~0u; gpio[0x814 / 4] = 0x0a000001; gpio[0x834 / 4] = 0x0a000003;
 reg[0] = 0x3e; reg[1] = 0x2f; reg[2] = 0x5c; pad[0] = 0xffe0ffff; vfe[0] = 0x20001;
 memset(card, 0, sizeof card); uint32_t *half = (uint32_t *)card[4096]; half[0] = 0x31564153; half[2] = 300000;
 // without the boot argument: nothing at all, not even the card
 for (bootArg = -1; bootArg < 1; bootArg++) { look(); CHECK(!S.have && !S.open); CHECK(ios6leo_camtest_set(1, 1) == -1); }
 CHECK(!cardReads && !cardWrites && !writes && !reads && clockOn.empty());
 look(); CHECK(S.have && S.card == LEO_CARD_GOOD && !S.stopped && !S.open && !S.passed && !S.result); unsigned r = cardReads; look(); CHECK(cardReads == r && !cardWrites && !writes && !reads && clockOn.empty());
 // nothing out of order, no other value
 for (unsigned v : {0u, 2u, 3u, 4u, 5u, 6u, 15u, 17u, 64u + 4, 512u + 1, ~0u}) CHECK(ios6leo_camtest_set(LEO_CK_START, v) == -1);
 for (unsigned k : {0u, 4u, 5u, ~0u}) CHECK(ios6leo_camtest_set(k, 1) == -1);
 CHECK(!cardWrites && !writes && !vfeTouches); static uint8_t part[LEO_CAMTEST_PART]; CHECK(ios6leo_camtest_picture(0, part) == -1);

 if (m == "full" || m == "nocard" || m == "badcard") {               // it cannot be written down: no step begins
  if (m == "full") half[2] = 4094 * 512 - 100; else if (m == "nocard") cardSectors = 0; else cardBad = true;
  CHECK(ios6leo_camtest_set(1, 1) == -1); look(); CHECK(S.card == LEO_CARD_NO && !S.result && clockOn.empty() && !cardWrites && !waiting && !reads); puts("OK"); return 0; }
 if (m == "nothread") { noThread = true; CHECK(ios6leo_camtest_set(1, 1) == -1); CHECK(!rec()->runs && !ctBusy); puts("OK"); return 0; }
 if (m == "dead") { mode = m; CHECK(run(1)); CHECK(S.result == LEO_CR_FAILED && S.why == LEO_CW_NO_CHIP && !S.passed && !rec()->runs); CHECK(ios6leo_camtest_set(1, 2) == -1); puts("OK"); return 0; }
 CHECK(run(1)); CHECK(S.result == LEO_CR_PASSED && S.passed == 2 && lastWrite == 8189 && cardWrites == 2 && !rec()->runs && !vfeTouches);
 if (m == "Sclamp" || m == "Sison") { mode = m; CHECK(run(2)); CHECK(S.result == LEO_CR_FAILED && S.why == LEO_CW_NO_CLOCK && S.passed == 2); CHECK(ios6leo_camtest_set(1, 3) == -1); puts("OK"); return 0; }
 CHECK(run(2)); CHECK(S.result == LEO_CR_PASSED && S.passed == 6); vfeTouches = 0;

 if (m == "freeze") {                                               // the phone stands still in COUNT: the thread never comes back
  CHECK(!ios6leo_camtest_set(1, 3)); CHECK(rec()->runs == 3); restart(); look(); CHECK(S.stopped == 3 && !S.passed && !S.open && !S.result);
  CHECK(run(1) && run(2)); CHECK(S.stopped == 3 && rec()->stopped == 3); CHECK(ios6leo_camtest_set(1, 3) == -1); restart(); look(); CHECK(S.stopped == 3);
  CHECK(run(1) && run(2) && run(3 + LEO_CK_AGAIN)); CHECK(S.result == LEO_CR_PASSED && !S.stopped && !rec()->stopped); puts("OK"); return 0; }
 if (m == "Snopclk" || m == "Srail") { mode = m; if (m == "Srail") vfe[0] = 0; CHECK(run(3)); CHECK(S.result == LEO_CR_FAILED && S.why == (m == "Srail" ? LEO_CW_NO_ANSWER : LEO_CW_NO_SENSOR) && !S.good); puts("OK"); return 0; }
 if (m == "nohalt") { mode = m; CHECK(run(3)); CHECK(S.result == LEO_CR_FAILED && S.why == LEO_CW_RESTART && S.restart && !S.open); CHECK(ios6leo_camtest_set(1, 1) == -1); puts("OK"); return 0; }
 if (m == "dark") { CHECK(!ios6leo_camtest_set(1, 3)); dark = 1; waiting(0, 0); look(); quiet(); CHECK(S.result == LEO_CR_LEFT && !S.why && !rec()->runs && S.passed == 6); dark = 0; CHECK(run(3)); CHECK(S.result == LEO_CR_PASSED); puts("OK"); return 0; }
 CHECK(run(3)); CHECK(S.result == LEO_CR_PASSED && S.passed == 14 && S.good == 1u << goodEdges && S.whole == S.good && !S.open && !S.sum);
 for (unsigned e = 0; e < 4; e++) if (e != goodEdges) CHECK(ios6leo_camtest_set(1, 4 + 16 * e) == -1);     // only a polarity that count found
 const unsigned raw = 4 + 16 * goodEdges;
 if (m == "nomem") { mode = m; CHECK(run(raw)); CHECK(S.why == LEO_CW_MEMORY && !S.open); puts("OK"); return 0; }
 if (m == "short") { mode = m; CHECK(run(raw)); CHECK(S.result == LEO_CR_FAILED && S.why == LEO_CW_BROKEN_PICTURE && !S.open && S.tried == S.good && S.sum && !rec()->passed); mode = ""; CHECK(run(raw)); CHECK(S.open); puts("OK"); return 0; }
 if (m == "overrun") { mode = m; CHECK(run(raw)); CHECK(S.why == LEO_CW_RESTART && S.restart && !S.open); puts("OK"); return 0; }
 if (m == "leave") { CHECK(!ios6leo_camtest_set(1, raw)); ios6leo_camtest_set(LEO_CK_STOP, 0); waiting(0, 0); look(); quiet(); CHECK(S.result == LEO_CR_LEFT && !S.open && !S.sum && !heap); puts("OK"); return 0; }
 CHECK(run(raw)); CHECK(S.result == LEO_CR_PASSED && S.open && S.passed == 30 && S.sum && rec()->passed == 1 && rec()->edge == goodEdges && rec()->check == ct_sum(rec()));
 { uint32_t h = 2166136261u; for (unsigned p = 0; p < LEO_CAMTEST_PARTS; p++) { CHECK(!ios6leo_camtest_picture(p, part)); if (!p) CHECK(cam_pixel(part, 100, 1) == 600 + 100 / 8); for (uint8_t x : part) h = (h ^ x) * 16777619u; } CHECK(h == S.sum); CHECK(ios6leo_camtest_picture(10, part) == -1); }
 CHECK(!ios6leo_camtest_set(LEO_CK_FORGET, 0)); look(); CHECK(!S.sum && !heap && S.open && ios6leo_camtest_picture(0, part) == -1);
 for (uint32_t i = 0; i < 8192; i++) if (i != 8189 && i != 4096) for (uint8_t x : card[i]) CHECK(!x);        // no other sector is written
 restart(); look();
#if LEO_CAMTEST_KEEP
 CHECK(S.open && S.keeps && !S.passed && clockOn[41] == false && camEdges == (int)goodEdges);
 CHECK(ct_app_begins() && rec()->runs == LEO_CS_APP); restart(); look(); CHECK(S.stopped == LEO_CS_APP && !S.open);        // it stood still in the app
 CHECK(run(1) && run(2) && run(3) && run(raw)); CHECK(S.open && !S.stopped); CHECK(ct_app_begins()); ct_app_ended(); restart(); look(); CHECK(S.open);
 rec()->keep = 0; rec()->check = ct_sum(rec()); restart(); look(); CHECK(!S.open);                                          // of a kernel that keeps nothing
#else
 CHECK(!S.open && !S.keeps && camEdges == -1 && !camFound);          // an old value opens nothing
 rec()->keep = 1; rec()->check = ct_sum(rec()); restart(); look(); CHECK(!S.open);
#endif
 rec()->stopped = 9; restart(); look(); CHECK(!S.stopped && !S.open && S.card == LEO_CARD_GOOD);                              // rubbish counts as nothing
 puts("OK"); return 0; }
