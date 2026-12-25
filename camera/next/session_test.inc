// PC test of cam_session. check.py puts this into a changed copy of camera_test.cpp, in front of main.
struct Test { unsigned done, copies, why, stopAfter; uint64_t started; bool finger, lit; };
static unsigned tQuit(void *w) { Test *t = (Test *)w; if (t->why) return t->why; if (t->stopAfter && t->done >= t->stopAfter) return CAM_END_CLOSED; if (T - t->started > 20000000000ULL) return CAM_END_NO_TAKER; return 0; }
static bool tWants(void *) { return true; }
static void tTake(void *w, const uint8_t *raw, bool last, bool) {
 Test *t = (Test *)w;
 if (last) { CHECK(!raw && t->copies); ++t->done; if (t->done == 3 && bad("Snoframes")) reg[0x100] = 0; if (t->done == 3 && bad("Sfault")) vfe[8] |= 1u << 20; return; }
 ++t->copies; CHECK(raw == camLiveVa[0] || raw == camLiveVa[1]);
 for (unsigned y = 0; y < 480; y += 37) for (unsigned x = 0; x < 648; x += 5) CHECK(cam_pixel(raw, x, y) == (y & 1 ? 600 : 100) + (x & 1 ? 50 : 0) + x / 8); }
static bool tLight(void *w, uint32_t *l, uint32_t *g, bool done) { Test *t = (Test *)w; if (done) { CHECK(*l == 500 && *g == 64); t->lit = true; return false; } *l = 500; *g = 64; return !t->lit; }
static int sessions(const std::string &m) {
 mode = ""; CHECK(cam_session(0) == CAM_END_START);                 // refused before a good raw
 CHECK(go(3, goodEdges) == 0); quiet();
 mode = m; if (m == "Srail") vfe[0] = 0;
 if (m == "Sfinger") leoAuxBusOwner->previousDown = true;
 Test t{}; t.stopAfter = m == "Sclosed" || m == "Sstuck" ? 6 : 0; t.started = T; if (m == "Sgone") t.why = CAM_END_CLOSED;
 const LeoCamTaker taker = {&t, tQuit, tWants, tTake, tLight};
 uint64_t from = T; unsigned why = cam_session(&taker); double took = (T - from) / 1e9;
 printf("%s: end %u after %.1f s, %u pictures, %u copies\n", m.c_str(), why, took, t.done, t.copies);
 if (m == "Sstuck") { CHECK(why == CAM_END_STUCK && clockOn[24] && clockOn[41] && clockOn[53] && !clockOn[40] && !resetHigh()); CHECK(cam_session(&taker) == CAM_END_STUCK); puts("OK"); return 0; }
 quiet(); CHECK(!running);
 if (m == "Sclosed") { CHECK(why == CAM_END_CLOSED && t.done == 6 && t.lit); CHECK(reg[0x202] == 1 && reg[0x203] == 244 && reg[0x204] == 0 && reg[0x205] == 64 && reg[0x104] == 0);
  t.done = 0; t.started = T; CHECK(cam_session(&taker) == CAM_END_CLOSED); quiet(); }                                          // and a second time
 else if (m == "Sgone") CHECK(why == CAM_END_CLOSED && !t.copies);
 else if (m == "Snoframes") CHECK(why == CAM_END_NO_PICTURE && t.done == 3 && took < 5);
 else if (m == "Sfault") CHECK(why == CAM_END_FAULT && t.done == 3);
 else if (m == "Sfinger") { CHECK(why == CAM_END_START && took < 5 && !t.copies); }
 else if (m == "Srail" || m == "Snopclk" || m == "Sison" || m == "Sclkbit") CHECK(why == CAM_END_START && !t.copies);
 else CHECK(!"unknown test");
 for (unsigned i = 0; i < 2; i++) if (camLive[i]) for (unsigned k = 0; k < CAM_BYTES; k++) CHECK(!camLiveVa[i][k]);               // no picture stays in memory
 puts("OK"); return 0; }
