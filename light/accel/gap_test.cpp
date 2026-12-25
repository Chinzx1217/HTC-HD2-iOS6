// Bus that fails in bursts, for gap_check.py: comes after the model of accel\tools\host_test.cpp and the real IOS6LeoAccel.h (-DOLD = the one of now)
static size_t have() { return packets.size(); }
static double until(double most) { size_t a = have(); uint64_t t = T; while (have() == a && T - t < (uint64_t)(most * 1e6)) run(1); return have() == a ? -1 : (T - t) / 1e6; }
static double longest(double ms) { double w = 0, g = 0; size_t a = have(); for (double i = 0; i < ms; i++) { run(1); if (have() != a) { a = have(); g = 0; } else if (++g > w) w = g; } return w; }
static bool bad;
static void want(bool ok, const char *what, double v) { printf(" %-66s %8.0f ms%s\n", what, v, ok ? "" : "  <-- too long"); bad |= !ok; }

int main() {
 IOService platform; char text[512]; setup(); args["leo_accel"] = 1; ios6leo_register_accel(&platform); IOS6LeoAccelService *s = accelService;
 s->opened = true; srand(1);
 for (uint32_t us : {100000u, 33334u}) {
  char w[90]; s->setProperties(interval(us)); run(2000); size_t a = have(); double g = longest(60000);
  snprintf(w, 90, "%u us, good bus, %u samples in 60 s", us, (unsigned)(have() - a)); want(g < 250, w, g);
  for (int percent : {5, 20, 40, 1040, 1060}) {
   nackOnly = percent > 1000; percent %= 1000; chance = percent; a = have(); g = longest(60000); chance = 0;
   snprintf(w, 90, "%u us, %d %% %s, %u samples in 60 s", us, percent, nackOnly ? "NACK" : "NACK or timeout", (unsigned)(have() - a)); want(g < 500 || !nackOnly && percent == 40 /* only shown */, w, g); nackOnly = 0; run(3000); }
 }
 s->setProperties(interval(33334)); run(2000);
 double worst = 0; for (int i = 0; i < 60; i++) { dead = true; run(100 + rand() % 5000); dead = false; double g = until(60000); if (g < 0) g = 60000; if (g > worst) worst = g; run(rand() % 3000); }
 want(worst < 500, "60 bursts of 0.1 to 5 s, nothing answers: back after at most", worst);
 dead = true; run(120000); dead = false; double g = until(60000); want(g >= 0 && g < 500, "nothing answers for 2 min: back after", g);
 dead = true; run(60000); s->setProperties(interval(0)); run(1000); s->setProperties(interval(33334)); run(300); dead = false; g = until(60000);
 want(g >= 0 && g < 500, "app closed and opened during a fault: first value after", g);
 dead = true; run(60000); s->setProperties(interval(0)); run(1000); dead = false; s->setProperties(interval(33334)); g = until(60000);
 want(g >= 0 && g < 500, "app opened just after a long fault: first value after", g);
 run(5000); leoAuxBusOwner->state.ready = 0; run(800); leoAuxBusOwner->state.ready = 1; g = until(60000); want(g >= 0 && g < 500, "touch clears the bus for 0.8 s: back after", g);
 run(5000); quarantine = true; run(200); quarantine = false; leoAuxBusOwner->state.ready = 1; g = until(60000); want(g >= 0 && g < 500, "our own transfer jams the bus: back after", g);
 run(5000); chip.reg[0x0a] = 1; run(20); g = longest(2000); want(g >= 0 && g < 500, "chip lost its setup: back after", g);
 for (int way = 0; way < 2; way++) { run(5000); onlyWay = way; g = until(60000); double l = longest(20000); onlyWay = -1; want(g >= 0 && g < 1000 && l < 500, way ? "only the way with STOP works: first value after" : "only the way of HTC works: first value after", g); }
 s->setProperties(interval(33334)); dead = true; held = 0; longestHeld = 0; uint64_t t = T; run(60000); double share = 100.0 * held / (T - t); dead = false;
 printf(" dead for 60 s: bus lock held %.1f %% of the time, %.1f ms at most in one piece\n", share, longestHeld / 1e6); bad |= longestHeld > 20500000 || share > 15;
 run(3000); s->command(false, text, 512); printf("%s", text); CHECK(strlen(text) < 419);
 size_t a = have(); CHECK(s->intervalUS == 33334); s->setProperties(interval(0)); run(1000); unsigned n = transfers; run(60000); CHECK(transfers == n && chip.reg[0x0a] == 1 && !chip.spi); (void)a;
 puts(bad ? "FAILED" : "GAP TEST OK"); return bad;
}
