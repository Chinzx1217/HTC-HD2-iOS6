// PC test of small movements: the real tick/poll/pollFrame, transport, tap filter and two-finger code (multitouch\touch_test.cpp
// holds the harness) for leo_touch_tap = 0, 8, 10, 1 (= 14 points). "Drag" = the point iOS got is 10 points from the landing.
#define main old_main
#include "../touch_test.cpp"
#undef main
#include <functional>
static double pts(double x, double y) { return hypot(x * 2 / 3, y * 0.6); }
struct Seen { double at, x, y; };
// path(ms) = finger in px; returns every place iOS was told while the finger was down
static std::vector<Seen> play(int tap, std::function<P(double)> path, double length, double every = 10.7) {
 std::map<std::string, uint32_t> a = A(1); a["leo_touch_tap"] = tap; if (!tap) a.erase("leo_touch_tap");
#ifdef SLOW
 a["leo_touch_slow"] = 1;
#endif
 start(a);
 double t = 100; for (; t <= 100 + length; t += every) panel.script.push_back(report(t, std::vector<P>(1, path(t - 100)))); panel.script.push_back(report(t, std::vector<P>()));
 std::vector<Seen> r; run(95); for (double u = 95; u < t + 60; u += 1) { size_t before = sent.size(); run(1); if (sent.size() > before) { feed(); if (phone.touch.count(1)) { Seen s = {(double)(sentAt.back() - 5000000000ULL) / 1e6 - 100, (double)phone.touch[1].first, (double)phone.touch[1].second}; r.push_back(s); } } }
 CHECK(phone.touch.empty()); return r; }
int main() {
 int taps[4] = {0, 8, 10, 1};
 puts("1. straight drag: real way of the finger (points) and time (ms) when iOS has 10 points; largest single step sent up to then");
 for (double speed : {15., 25., 40., 80., 150., 400.}) { printf(" %3.0f points/s:", speed); for (int k : taps) {
   std::function<P(double)> f = [=](double ms) { P p = {240, 600 - speed * ms / 1000 / 0.6}; return p; }; std::vector<Seen> r = play(k, f, fmin(2500, 100 / speed * 1000)); double step = 0; size_t i = 1; CHECK(r.size() > 2);
   for (; i < r.size(); i++) { step = fmax(step, pts(r[i].x - r[i - 1].x, r[i].y - r[i - 1].y)); if (pts(r[i].x - r[0].x, r[i].y - r[0].y) >= 10) break; }
   if (i < r.size()) printf("  tap=%d way %4.1f at %4.0f step %4.1f |", k, speed * r[i].at / 1000, r[i].at, step); else printf("  tap=%d NEVER |", k); } puts(""); }
 puts("2. finger moves W points in 150 ms, rests 350 ms, then goes on at 60 points/s: real way when iOS has 10 points");
 for (double w : {5., 7., 9.}) { printf(" W=%.0f:", w); for (int k : taps) {
   std::function<double(double)> way = [=](double ms) { return ms < 150 ? w * ms / 150 : ms < 500 ? w : w + 60 * (ms - 500) / 1000; }; std::function<P(double)> f = [=](double ms) { P p = {240, 600 - way(ms) / 0.6}; return p; };
   std::vector<Seen> r = play(k, f, 1500); size_t i = 1; for (; i < r.size() && pts(r[i].x - r[0].x, r[i].y - r[0].y) < 10; i++); if (i < r.size()) printf("  tap=%d %4.1f", k, way(r[i].at)); else printf("  tap=%d NEVER", k); } puts(""); }
 puts("3. taps that roll R points in 90 ms and lift: farthest place iOS got (below 10 = still a tap)");
 for (double w : {8., 9., 11., 13.}) { printf(" R=%.0f:", w); for (int k : taps) { std::function<P(double)> f = [=](double ms) { P p = {240 + fmin(ms / 90, 1) * w * .6 * 1.5, 600 - fmin(ms / 90, 1) * w * .8 / .6}; return p; };
   std::vector<Seen> r = play(k, f, 100); double far = 0; for (Seen &s : r) far = fmax(far, pts(s.x - r[0].x, s.y - r[0].y)); printf("  tap=%d %4.1f", k, far); } puts(""); }
 puts("4. in the middle of a drag, turning every 300 ms: longest time without an event although the finger moved 1 px or more, and largest error (points)");
 for (double speed : {20., 60., 200.}) { printf(" %3.0f points/s:", speed); for (int k : taps) {
   std::function<P(double)> f = [=](double ms) { double v = speed / 0.6 / 1000, y = 600 - fmin(ms, 1200) * v; if (ms > 1200) { double u = fmod(ms - 1200, 600); y += (u < 300 ? u : 600 - u) * v; } P p = {240, y}; return p; };
   std::vector<Seen> r = play(k, f, 3000); double gap = 0, err = 0; for (size_t i = 1; i < r.size(); i++) if (r[i - 1].at > 1100) { double g = 0; for (double u = r[i - 1].at; u < r[i].at; u += 1) if (fabs(f(u).y - f(r[i - 1].at).y) >= 1.5) ++g; gap = fmax(gap, g); if (r[i].at < 2990) err = fmax(err, fabs(r[i].y - f(r[i].at).y) * 0.6); }
   printf("  tap=%d late %3.0f ms error %4.1f |", k, gap, err); } puts(""); }
 return 0; }
