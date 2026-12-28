// PC test of the chip pictures, the comparison and the photos (next11). check.py puts this into a changed copy of next9\out\old.cpp, in front of main.
struct Pic { unsigned done, copies, chip, raw, stopAfter, asks, path; bool can, want; uint64_t started; };
static unsigned pQuit(void *w) { Pic *t = (Pic *)w; if (t->done >= t->stopAfter) return CAM_END_CLOSED; return T - t->started > 40000000000ULL ? CAM_END_NO_TAKER : 0; }
static void nearly(int a, int b, int by) { if (a - b > by || b - a > by) { printf("FAILED: %d is not %d\n", a, b); exit(1); } }
static void rawRight(const uint8_t *p, const LeoCamShape &s) {
 for (unsigned y = 0; y < s.h; y += 37) for (unsigned x = 0; x < s.w; x += 7) { uint32_t w; memcpy(&w, p + y * s.row + x / 6 * 8 + (x % 6 > 2 ? 4 : 0), 4); uint64_t both; memcpy(&both, p + y * s.row + x / 6 * 8, 8);
  CHECK((int)(both >> 10 * (x % 6) & 1023) == rawPoint(s.x + x, s.y + y, s.wide)); } }
static void pTake(void *w, const uint8_t *raw, bool last, bool) {
 Pic *t = (Pic *)w; if (last) { ++t->done; return; }
 ++t->copies; const LeoCamShape s = cam_shape(camPath);
 if (camPath == CAM_PATH_RAW) { ++t->raw; rawRight(raw, s); return; }
 CHECK(camPath == CAM_PATH_CHIP); ++t->chip;
 if (t->chip == 1 && dumpTo) { FILE *f = fopen(dumpTo, "wb"); int32_t head[3] = {(int32_t)s.ow, (int32_t)s.oh, 0}; fwrite(head, 4, 3, f); for (int v : camProof.value) fwrite(&v, 4, 1, f); fwrite(raw, 1, s.bytes, f); fclose(f); }
 for (unsigned y = 1; y < s.oh; y += 31) for (unsigned x = 1; x < s.ow; x += 13) { int q[3]; chipPoint(x, y, s.ow, q); nearly(raw[y * s.ow + x], q[0], 1); } }
static bool pLight(void *, uint32_t *l, uint32_t *g, bool done) { if (!done) { *l = 768; *g = 128; } return false; }
static unsigned pPhoto(void *w, unsigned what, unsigned path) {
 Pic *t = (Pic *)w; if (what == 2) return t->can; if (what == 0) return t->want && t->done >= 3;
 CHECK(t->want && !running); t->want = false; t->path = path; if (path) { CHECK(camBig && !(camBigPa & 4095)); rawRight(camBigVa, cam_shape(path - 1)); } return 0; }
static int pictures(const std::string &m) {
 mode = ""; CHECK(go(3, goodEdges) == 0); quiet(); mode = m;
 if (m == "Poff") chipArg = 0; if (m == "P320") chipArg = 2; if (m == "Pwide") photoArg = 1; if (m == "Pmiddle") photoArg = 0;
 const LeoCamTaker taker = {0, pQuit, tWants, pTake, pLight, pPhoto};
 const bool refused = m == "Pmixed" || m == "Pnofinish" || m == "Pread", chip = !refused && m != "Pold" && m != "Poff";
 for (int turn = 0; turn < 2; turn++) {
  Pic t{}; t.stopAfter = 8; t.can = m != "Pold"; t.want = t.can && m != "Poff"; t.started = T; LeoCamTaker k = taker; k.who = &t;
  const uint64_t from = T; const unsigned why = cam_session(&k);
  printf("%s %d: end %u after %.1f s, %u pictures (%u chip %u raw), proof %d likeness %d, photo %u/%u, less %d\n", m.c_str(), turn, why, (T - from) / 1e9, t.done, t.chip, t.raw, camProof.value[0], camProof.value[1], t.path, (unsigned)camLast.photo, camSizeLess);
  if (m == "Pguard") { CHECK(why == CAM_END_FAULT && !t.copies && camStuck && camUnsound); quiet(); CHECK(cam_session(&k) == CAM_END_STUCK); break; }
  CHECK(why == CAM_END_CLOSED && t.done == 8 && !camStuck); quiet(); CHECK(!running && camPath == CAM_PATH_RAW && !camLast.errors);
  CHECK(chip ? t.chip && !t.raw : t.raw && !t.chip); CHECK(camLast.path == (chip ? (unsigned)CAM_PATH_CHIP : (unsigned)CAM_PATH_RAW));
  CHECK((int)camProof.state == (m == "Pdark" ? 0 : refused ? 2 : chip ? 1 : 0)); CHECK(camSizeLess == (m == "Pless") || refused);
  const unsigned want = !t.can || m == "Poff" ? 0 : m == "Pwide" || m == "Pbig" ? 3 : m == "Pshort" || m == "Pover" ? 16 + 3 : m == "Pmiddle" || m == "Pbigger" ? 1 : 4;
  CHECK(camLast.photo == want && t.path == (want & 15)); CHECK(!t.want);
  CHECK(reg[0x34c] == 0x05 && reg[0x387] == 3 && reg[0x104] == 0);
  for (unsigned i = 0; i < 2; i++) for (unsigned q = 0; q < CAM_BYTES; q++) CHECK(!camLiveVa[i][q]);
 }
 CHECK(!cam_lens(0) && !cam_lens(100) && !cam_lens(1)); CHECK(!heap || heap == 162 * 120 + 864 * 480); puts("OK"); return 0; }
