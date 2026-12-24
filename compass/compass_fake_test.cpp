// PC test of leo_mfake / leo_gfake=8: both real drivers on a virtual clock, then heading maths written separately from the driver:
// fixed error by a sphere fit over the figure-8 part, tilt from the accelerometer, heading of the top edge.
#include "mock.h"
#include <cmath>
enum { LEO_TOUCH_TIMEOUT = -3 };
typedef uint32_t u32;
static unsigned compassBus;
static int leo_touch_gsensor_write(LeoTouchState *, uint32_t, const uint8_t *, uint32_t) { return 0; }
static int leo_touch_gsensor_read(LeoTouchState *, uint32_t, uint8_t *d, uint32_t) { d[0] = 0x20; d[1] = 0x40; return 0; }
static int leo_touch_compass_reset(LeoTouchState *, uint32_t) { ++compassBus; return 0; }
static int leo_touch_compass_write(LeoTouchState *, uint32_t, const uint8_t *, uint32_t) { ++compassBus; return 0; }
static int leo_touch_compass_read(LeoTouchState *, uint32_t, uint8_t *, uint32_t) { ++compassBus; return 0; }
#include "IOS6LeoAccel.h"
#include "IOS6LeoCompass.h"
static void run(double ms) { uint64_t end = T + (uint64_t)(ms * 1e6); for (;;) { IOTimerEventSource *n = 0; for (IOTimerEventSource *t : IOTimerEventSource::all) if (t->at && (!n || t->at < n->at)) n = t; if (!n || n->at > end) break; if (n->at > T) T = n->at; n->at = 0; n->f(n->o, n); } if (T < end) T = end; }
static OSDictionary *ask(uint32_t v) { OSDictionary *d = new OSDictionary; d->m["ReportInterval"] = OSNumber::withNumber(v, 32); return d; }
static void get(const Packet &p, double *v) { for (int i = 0; i < 3; i++) { int32_t w; memcpy(&w, p.b + 48 + 4 * i, 4); v[i] = w / 65536.0; } }
static int type(const Packet &p) { int32_t w; memcpy(&w, p.b + 20, 4); return w; }
static bool solve(double a[4][5], double *x) { for (int i = 0; i < 4; i++) { int p = i; for (int j = i; j < 4; j++) if (fabs(a[j][i]) > fabs(a[p][i])) p = j; if (fabs(a[p][i]) < 1e-6) return false; for (int k = 0; k < 5; k++) std::swap(a[i][k], a[p][k]);
  for (int j = 0; j < 4; j++) if (j != i) { double f = a[j][i] / a[i][i]; for (int k = 0; k < 5; k++) a[j][k] -= f * a[i][k]; } } for (int i = 0; i < 4; i++) x[i] = a[i][4] / a[i][i]; return true; }

int main(int, char **argv) {
 IOService platform; leoAuxBusOwner = new IOHIDEventService; leoAuxBusOwner->init(); leoAuxBusOwner->lock = IOLockAlloc(); leoAuxBusOwner->state.ready = 1;
 args["leo_accel"] = 1; args["leo_gfake"] = 8; args["leo_compass"] = 1; args["leo_mfake"] = atoi(argv[1]);
 ios6leo_register_accel(&platform); ios6leo_register_compass(&platform); CHECK(accelService && compassService && registered == 2);
 accelService->opened = compassService->opened = true; accelService->setProperties(ask(50000)); compassService->setProperties(ask(50000));
 run(39000); CHECK(packets.size() > 1000 && !compassBus);
 double m[4][5] = {{0}}, x[4], v[3], g[3] = {0}; unsigned n = 0;
 for (auto &p : packets) if (type(p) == 21) { get(p, v); double r[5] = {2 * v[0], 2 * v[1], 2 * v[2], 1, v[0] * v[0] + v[1] * v[1] + v[2] * v[2]}; for (int i = 0; i < 4; i++) for (int k = 0; k < 5; k++) m[i][k] += r[i] * r[k]; ++n; }
 CHECK(solve(m, x)); printf("figure 8: %u samples, fixed error found %.1f %.1f %.1f (true 25 -18 12), field %.1f uT (true 39.1)\n", n, x[0], x[1], x[2], sqrt(x[3] + x[0] * x[0] + x[1] * x[1] + x[2] * x[2]));
 CHECK(fabs(x[0] - 25) < 1.5 && fabs(x[1] + 18) < 1.5 && fabs(x[2] - 12) < 1.5);
 double worst = 0; run(1500);
 for (int k = 0; k < 12; k++) { packets.clear(); run(k ? 15000 : 8000); for (auto &p : packets) if (type(p) == 21) get(p, v); else get(p, g); double b[3], e[3], no[3], l = sqrt(g[0] * g[0] + g[1] * g[1] + g[2] * g[2]); CHECK(l > 0.95 && l < 1.05);
  for (int i = 0; i < 3; i++) { b[i] = v[i] - x[i]; g[i] /= l; }
  e[0] = g[1] * b[2] - g[2] * b[1]; e[1] = g[2] * b[0] - g[0] * b[2]; e[2] = g[0] * b[1] - g[1] * b[0]; l = sqrt(e[0] * e[0] + e[1] * e[1] + e[2] * e[2]); for (double &q : e) q /= l;
  no[1] = e[2] * g[0] - e[0] * g[2]; double h = fmod(atan2(e[1], no[1]) * 57.29578 + 360, 360), d = fabs(fmod(h - 30 * k + 540, 360) - 180); if (d > worst) worst = d; CHECK(leoFakeHeading == 30 * k && d < 5); }
 printf("tilt %s: 12 headings, largest error %.1f degrees; compass bus transfers %u\nOK\n", argv[1][0] == '2' ? "45" : "0", worst, compassBus); return 0;
}