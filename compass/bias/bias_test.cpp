// PC test of leo_cbias / `compass bias`: the real, changed IOS6LeoCompass.h and the real boot argument reader of bootargs.c on the
// chip model of compass_test.cpp. chip_model.inc = that file without its main(); one DAC step is chipStep/10 counts here, not exactly 16.
#include "chip_model.inc"
#include <cmath>
#include <random>
static std::mt19937 rnd(7);
static double uni(double a, double b) { return a + (b - a) * (rnd() / 4294967296.0); }
static const double PI = acos(-1.0);
struct V { double v[3]; };
struct Turn { double m[3][3]; // world (east, north, up) to phone (iOS axes)
 V operator*(const V &a) const { V r; for (int i = 0; i < 3; i++) r.v[i] = m[i][0] * a.v[0] + m[i][1] * a.v[1] + m[i][2] * a.v[2]; return r; } };
static Turn anyTurn() { double q[4], n = 0; std::normal_distribution<double> g; for (double &x : q) { x = g(rnd); n += x * x; } n = sqrt(n); double w = q[0] / n, x = q[1] / n, y = q[2] / n, z = q[3] / n;
 return Turn{{{1 - 2 * (y * y + z * z), 2 * (x * y - w * z), 2 * (x * z + w * y)}, {2 * (x * y + w * z), 1 - 2 * (x * x + z * z), 2 * (y * z - w * x)}, {2 * (x * z - w * y), 2 * (y * z + w * x), 1 - 2 * (x * x + y * y)}}}; }
static const V earth = {{0, 39.4, 6.9}}; // 40 uT, 10 degrees upwards
static const int own[3] = {118, 9, -22};  // the phone's own field, chip axes, DAC 0
static int mapNow = 243;
static void hold(const Turn &t) { V f = t * earth; for (int i = 0; i < 3; i++) { int d = i == 0 ? mapNow / 100 : i == 1 ? mapNow / 10 % 10 : mapNow % 10; chip.field[(d - 1) % 3] = (int)lround(d > 3 ? -f.v[i] : f.v[i]); } }
static void boot(const char *line) { snprintf(bootLine, sizeof(bootLine), "%s", line); }
static V last() { V r; for (int i = 0; i < 3; i++) r.v[i] = word(packets.back(), 48 + 4 * i) / 65536.0; return r; }
static double off(const V &a, const V &b) { double s = 0; for (int i = 0; i < 3; i++) s += (a.v[i] - b.v[i]) * (a.v[i] - b.v[i]); return sqrt(s); }
static double worstOf(IOS6LeoCompassService *s, int n, bool resets) { double w = 0; for (int k = 0; k < n; k++) { Turn t = anyTurn(); hold(t); if (resets) s->setProperties(prop("IOHIDCompasssResetDAC", 1)); run(resets ? 1500 : 400); w = std::max(w, off(last(), t * earth)); } return w; }

int main(int argc, char **argv) {
 IOService platform; char text[600]; leoAuxBusOwner = new IOHIDEventService; leoAuxBusOwner->init(); leoAuxBusOwner->lock = IOLockAlloc(); leoAuxBusOwner->state.ready = 1;
 memset(&chip, 0, sizeof(chip)); chip.way = 1; chip.dacWorks = true; chip.reg[0xe0] = 3; chip.reg[0x66] = 0xc7; for (int i = 0; i < 3; i++) chip.offset[i] = own[i];
 std::string mode = argc > 1 ? argv[1] : "";
 if (mode == "parse") {
  int b[3] = {5, 6, 7}, h[3] = {8, 9, 10}; char t[48];
  for (const char *bad : {"", "1,2", "1,2,", "1,2,3,", "1,2,3@", "1,2,3@4,5", "1,2,3@4,5,6,7", "1,2,3@4,5,128", "2201,0,0", "a,b,c", "1,,2", "--1,2,3", "1,2,3x", "999999,1,1", "1 ,2,3"}) CHECK(!leo_mag_parse_bias(bad, b, h) && b[0] == 5 && h[2] == 10);
  struct { const char *line; int v[6]; } good[] = {{"-v leo_cbias=-4,-14,2@-7,1,1 leo_cmap=243", {-4, -14, 2, -7, 1, 1}}, {"leo_cbias=118,9,-22", {118, 9, -22, 0, 0, 0}}, {"x=1 leo_cbias=0,0,0@0,-1,0", {0, 0, 0, 0, -1, 0}},
   {"leo_cbias=07,8,9@1,2,3 y", {7, 8, 9, 1, 2, 3}}, {"leo_cbias=-2200,-2200,-2200@-127,-127,-127", {-2200, -2200, -2200, -127, -127, -127}}};
  for (auto &g : good) { boot(g.line); memset(t, 0, sizeof(t)); CHECK(PE_parse_boot_argn("leo_cbias", t, sizeof(t)) && leo_mag_parse_bias(t, b, h)); for (int i = 0; i < 3; i++) CHECK(b[i] == g.v[i] && h[i] == g.v[3 + i]); }
  for (const char *l : {"leo_cbias=5", "leo_cbias=0", "leo_cbias", "leo_cbias=0x2c2c2c31"}) { boot(l); memset(t, 0, sizeof(t)); if (PE_parse_boot_argn("leo_cbias", t, sizeof(t))) CHECK(!leo_mag_parse_bias(t, b, h)); }
  puts("reader: real bootargs.c, 5 good lines, 19 bad ones refused OK"); return 0; }

 bool given = mode == "bootarg" || mode.substr(0, 3) == "log" || mode == "magnet";
 // what the measurement would give: own field as it reads with the DAC at -7,1,1
 int at[3]; const int home[3] = {-7, 1, 1}; for (int i = 0; i < 3; i++) at[i] = own[i] + (chipStep * home[i]) / 10;
 char arg[80]; snprintf(arg, sizeof(arg), "leo_compass=1 leo_cmap=243 leo_cbias=%d,%d,%d@-7,1,1", at[0], at[1], at[2]);
 if (mode.substr(0, 3) == "log") mapNow = atoi(mode.c_str() + 3);
 boot(mode == "bootarg" || mode == "magnet" ? arg : mode == "map" || mode.substr(0, 3) == "log" ? "leo_compass=1" : mode == "bootmap" ? "leo_compass=1 leo_cmap=516" : "leo_compass=1 leo_cmap=243");
 ios6leo_register_compass(&platform); IOS6LeoCompassService *s = compassService; CHECK(s);
 if (given && mode.substr(0, 3) == "log") { // the text the phone would print, for evaluate.py
  Turn t = anyTurn(); for (int k = 0; k < 47; k++) { if (k * 16 / 40 != (k - 1) * 16 / 40) t = k == 20 ? Turn{{{1, 0, 0}, {0, 1, 0}, {0, 0, 1}}} : anyTurn(); hold(t); // a new position every 4 s, one flat with the top edge to the north
   V g = t * V{{0, 0, -256}}; for (double &x : g.v) x += uni(-4, 4);
   if (!k) { ios6leo_compass_command(true, text, 460); run(400); }
   printf("accel read\naccel raw x=%d y=%d z=%d  ios x=%d y=%d z=%d (256 = 1 g) moving or tilted, 90 ms ago\n published=1\nhd2> \n", (int)-g.v[0], (int)-g.v[1], (int)g.v[2], (int)g.v[0], (int)g.v[1], (int)g.v[2]);
   run(700); ios6leo_compass_command(true, text, 460); printf("compass read\n%shd2> \n", text); run(700); }
  return 0; }
#ifdef LIVE_MAP
 if (mode == "bootmap") { CHECK(ios6leo_compass_map(-1) == 516 && ios6leo_compass_map(123) == 123 && ios6leo_compass_map(0) == 516); puts("leo_cmap=516: 0 goes back to it OK"); return 0; }
 if (mode == "map") {
  s->opened = true; s->setProperties(prop("ReportInterval", 50000)); CHECK(ios6leo_compass_map(-1) == 123);
  for (int i = 0; i < 3; i++) chip.offset[i] = 0;
  auto heading = [&](int north) { double a = north * PI / 180; Turn t = {{{cos(a), -sin(a), 0}, {sin(a), cos(a), 0}, {0, 0, 1}}}; hold(t); run(400); V v = last(); int h = (int)lround(atan2(-v.v[0], v.v[1]) * 180 / PI); return ((h + 360) % 360 + 2) / 5 * 5 % 360; };
  puts("flat phone, no fixed error; shown when the top edge really points to N  E  S  W");
  for (int now : {243, 123}) for (int is : {123, 243, 453, 513, 426, 156}) { mapNow = is; CHECK(ios6leo_compass_map(now) == now); int h[4]; for (int k = 0; k < 4; k++) h[k] = heading(90 * k); printf("  kernel uses %d, right is %d: %3d %3d %3d %3d\n", now, is, h[0], h[1], h[2], h[3]); if (now == is) for (int k = 0; k < 4; k++) CHECK(h[k] == 90 * k); if (now == 243 && is == 123) CHECK(h[0] == 270 && h[1] == 0 && h[2] == 90 && h[3] == 180); }
  // a fixed error instead of a wrong map: the four readings are not turned by the same angle
  mapNow = 243; ios6leo_compass_map(243); for (int size : {20, 60}) { chip.offset[1] = size; int h[4]; for (int k = 0; k < 4; k++) h[k] = heading(90 * k); printf("  right map, fixed error of %d uT: %3d %3d %3d %3d\n", size, h[0], h[1], h[2], h[3]); }
  // live, together with the correction, and nothing wrong is taken
  for (int i = 0; i < 3; i++) chip.offset[i] = own[i]; mapNow = 123; CHECK(ios6leo_compass_map(123) == 123);
  char set[80]; snprintf(set, sizeof(set), "%d,%d,%d@-7,1,1", at[0], at[1], at[2]); ios6leo_compass_bias(set, text, 460); run(400); CHECK(worstOf(s, 100, false) < 3);
  for (int bad : {1, 12, 120, 122, 124, 723, 1234, 1000000000, 667}) CHECK(ios6leo_compass_map(bad) == -1 && ios6leo_compass_map(-1) == 123);
  CHECK(worstOf(s, 20, false) < 3); ios6leo_compass_map(243); CHECK(worstOf(s, 20, false) > 30); s->command(false, text, 460); CHECK(strstr(text, "map=243")); CHECK(ios6leo_compass_map(0) == 123 && worstOf(s, 50, true) < 3);
  puts("map live, with a correction; wrong ones refused; 0 = as at the start OK"); return 0; }
#endif
 s->opened = true; s->setProperties(prop("ReportInterval", 50000));
 do hold(anyTurn()); while (chip.field[0] + own[0] < 100 || chip.field[0] + own[0] > 108); run(3000); // as on the phone: 106 at first, just inside the range CHECK(packets.size() > 20);
 if (mode == "today") {
  double w = worstOf(s, 300, true); printf("without a correction: iOS gets the phone's own field in full, largest error %.0f uT\n", w); CHECK(w > 100);
  ios6leo_compass_bias("", text, 460); CHECK(!strcmp(text, "compass bias off\n")); return 0; }
 if (mode == "inflight") { // locationd asks again while a measurement made with the old DAC is still running
  int bad = 0; for (int k = 0; k < 400; k++) { hold(anyTurn()); s->setProperties(prop("IOHIDCompasssResetDAC", 1)); run(uni(900, 1400)); s->command(false, text, 460);
   for (int i = 0; i < 3; i++) if (chip.reg[0xc2 + i] < 18 || chip.reg[0xc2 + i] > 238) { ++bad; break; } if (bad && strstr(text, "searching")) continue; if (bad) break; }
  printf("400 repeated searches at any moment: %s\n", bad ? "one ended at the end of the range" : "all found the range"); return bad ? 3 : 0; }
 if (mode == "live") {
  CHECK(worstOf(s, 20, false) > 60);
  char set[80]; snprintf(set, sizeof(set), "%d,%d,%d@-7,1,1", at[0], at[1], at[2]); ios6leo_compass_bias(set, text, 460); printf("%s", text); CHECK(strstr(text, "@-7,1,1"));
  run(400); CHECK(chip.code(0) == -7 && chip.code(1) == 1 && chip.code(2) == 1);
  double w = worstOf(s, 300, false); printf("compass bias, live: largest error %.1f uT\n", w); CHECK(w < 3);
  ios6leo_compass_bias("1,2", text, 460); CHECK(!strncmp(text, "usage", 5)); CHECK(worstOf(s, 20, false) < 3);
  ios6leo_compass_bias("off", text, 460); CHECK(!strcmp(text, "compass bias off\n")); Turn t = anyTurn(); hold(t); run(400); V r = t * earth, l = last(); double d = off(l, r), e = sqrt(at[0] * at[0] + at[1] * at[1] + at[2] * at[2]); CHECK(fabs(d - e) < 3);
  s->setProperties(prop("IOHIDCompasssResetDAC", 1)); run(1500); s->command(false, text, 460); CHECK(!strstr(text, "searching") && strstr(text, "searches=2")); puts("wrong text changes nothing; off = as before, with a normal search OK"); return 0; }
 if (mode == "bootarg") {
  unsigned n = measurements; double a = worstOf(s, 300, false), b = worstOf(s, 300, true); s->command(false, text, 460); CHECK(strstr(text, "searches=0") && measurements > n);
  printf("leo_cbias, DAC step %.1f: largest error %.1f uT, and %.1f with a new search asked for before each of 300 positions; no search was needed\n", chipStep / 10.0, a, b); CHECK(a < 3 && b < 3); return 0; }
 if (mode == "magnet") { double w = 0, away = 0; int seen = 0;
  for (int k = 0; k < 60; k++) { Turn t = anyTurn(); hold(t); chip.offset[k % 3] = own[k % 3] + (k & 1 ? 700 : -700); run(2500); CHECK(chip.reg[0xc2 + k % 3] > 18 && chip.reg[0xc2 + k % 3] < 238);
   V m = last(); (void)m; chip.offset[k % 3] = own[k % 3]; run(2500); away = std::max(away, off(last(), t * earth)); s->setProperties(prop("IOHIDCompasssResetDAC", 1)); run(400); w = std::max(w, off(last(), t * earth)); seen++; }
  s->command(false, text, 460); printf("strong magnet %d times: largest error after it %.1f uT, after the reset of locationd %.1f uT; DAC step %.1f\n", seen, away, w, chipStep / 10.0); CHECK(w < 3 && away < 12); return 0; }
 printf("unknown mode\n"); return 1;
}
