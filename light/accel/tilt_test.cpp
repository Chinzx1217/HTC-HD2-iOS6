// For tilt_check.py: the real IOS6LeoAccel.h and the real leo_touch_transport.c on a register model of the bus (100 kHz, 90 us a byte) with the
// panel (a report every 10 ms while a finger is down) and the microP. The model is an ASSUMPTION; it proves order and times, not the phone.
static int lossy, met, near_, lightReads, lightLate; static uint64_t asked, lightEnd;
static struct { int on, reading, target, last, lost; unsigned at; uint64_t next; uint8_t w[8]; unsigned n; } b;
static bool finger, line; static uint64_t reportAt, lineAt, worstWait, sumWait; static unsigned reports;
static void microWrite() {
 uint8_t c = b.w[0], *d = b.w + 1; bool accel = c == 0x21 || (c >= 0x73 && c <= 0x79); if (accel && T - lightEnd < 18000000) ++near_;
 if (c == 0x21) chip.spi = d[0]; else if (c == 0x74) chip.selected = d[0]; else if (c == 0x73) chip.reg[d[0]] = d[1];
 else if (c == 0x76) { asked = T; for (int i = 0; i < 3; i++) chip.latched[i] = chip.reg[0x0a] & 1 ? 0 : chip.pose[i]; }
 else if (c == 0x90 || c == 0x91) { if (asked) ++met; lightEnd = T; } }
static uint8_t microByte(unsigned at) {
 uint8_t c = b.w[0]; if (c == 0x33) { if (asked) ++met; lightEnd = T; return at ? 60 : 0; } if (T - lightEnd < 18000000) ++near_;
 if (c == 0x75) return at ? chip.reg[chip.selected] : chip.selected; if (c == 0x79 && at) asked = 0;
 uint16_t v = (uint16_t)(chip.latched[(c - 0x77) % 3] << 6); return at ? v & 0xff : v >> 8; }
static uint32_t rdr(void *, uint32_t r, uint32_t off) {
 T += 900; if (r == LEO_TOUCH_GPIO1) return off == 0x858 && !line ? 1u << 24 : 0; if (r != LEO_TOUCH_I2C) return 0;
 if (off == 0x10) return 0x300; if (off == 8) return !b.on || b.lost ? 0 : 0x300 | (b.reading && T >= b.next ? 0x1802 : 0);
 if (off != 0xc) return 0;
 uint8_t v; if (b.target == 0x15) { static const uint8_t p[9] = {0x5a, 0x11, 0x20, 0x20, 0, 0, 0, 0, 2}; v = b.at < 9 ? p[b.at] : 0; if (b.at == 8) { if (!finger) v = 0; line = false; } } else v = microByte(b.at);
 b.at++; b.next = T + 90000; if (b.last == 2) b.on = 0; else if (b.last) b.last = 2; return v; }
static void wrr(void *, uint32_t r, uint32_t off, uint32_t v) {
 T += 900; if (r != LEO_TOUCH_I2C || off) return;
 if ((v & 0x300) == 0x300) { b.on = b.lost = 0; return; }
 if (v & 0x100) { b.target = (v & 0xff) >> 1; b.reading = v & 1; b.on = 1; b.at = b.last = 0; b.next = T + 180000; if (!b.reading) b.n = 0; b.lost = b.reading && b.target == 0x66 && lossy && rand() % 100 < lossy; T += b.reading ? 0 : 90000; return; }
 if (b.reading) { b.last = 1; return; }
 if (b.n < 8) b.w[b.n++] = (uint8_t)v; T += 90000; if (v & 0x200) { b.on = 0; if (b.target == 0x66) microWrite(); } }
static uint64_t now_(void *) { return T; } static int wait_(void *, uint32_t us) { T += us * 1000ULL; return 1; }
static IOHIDEventService *touch;
static void panel() { while (T >= reportAt) { if ((finger || touch->state.last_contacts) && !line) { line = true; lineAt = reportAt; } reportAt += 10000000; } }
static void touchTick(OSObject *, IOTimerEventSource *t) {              // as leo_touch_watch: looks at the line, reads at least every 20 ms
 static uint64_t full; panel(); CHECK(!touch->lock->n);
 if (line || T >= full) { full = T + (finger ? 10000000 : 20000000); LeoTouchReport rep; bool had = line; int r = leo_touch_transport_poll(&touch->state, &rep);
  if (r > 0) { touch->previousDown = rep.down; if (had) { uint64_t w = T - lineAt; sumWait += w; ++reports; if (w > worstWait) worstWait = w; } } else CHECK(r == 0 || r == LEO_TOUCH_NOT_READY); }
 t->setTimeoutMS(2); }
static void lightTick(OSObject *, IOTimerEventSource *t) {
 uint8_t d[3]; static uint64_t due; if (!due) due = T; int r = leo_touch_sensor_read(&touch->state, 0x33, d, 2, 0);
 if (r == LEO_TOUCH_NOT_READY) { if (finger) due = T; t->setTimeoutMS(20); return; } /* with a finger down the light rests, as before */ if (r == LEO_TOUCH_OK) ++lightReads; if ((int)((T - due) / 1000000) > lightLate) lightLate = (int)((T - due) / 1000000); due = T + 1000000000; t->setTimeoutMS(1000); }

int main(int argc, char **argv) {
 IOService platform; char text[512]; setup(); touch = leoAuxBusOwner; bool share = atoi(argv[1]), space = atoi(argv[2]); (void)argc;
 LeoTouchState &s = touch->state; s.io.read = rdr; s.io.write = wrr; s.io.now_ns = now_; s.io.delay_us = wait_; s.io.poll_bound = 65536;
 args["leo_accel"] = 1; args["leo_gtouch"] = share; args["leo_micro_space"] = space; ios6leo_register_accel(&platform); IOS6LeoAccelService *a = accelService; a->opened = true;
 reportAt = T; IOTimerEventSource::timerEventSource(0, touchTick)->setTimeoutMS(1); IOTimerEventSource::timerEventSource(0, lightTick)->setTimeoutMS(700);
 auto part = [&](const char *name, double ms) { size_t p = packets.size(); worstWait = sumWait = reports = 0; met = near_ = 0; run(ms);
  printf(" %-44s tilt %5.1f a second; touch report: %3u a second, waits %.2f ms on average, %.2f at most; met %d, too near %d\n", name, (packets.size() - p) / ms * 1000, (unsigned)(reports / ms * 1000), reports ? sumWait / 1e6 / reports : 0, worstWait / 1e6, met, near_);
  if (space) CHECK(!met && !near_); return (packets.size() - p) / ms * 1000; };
 finger = true; part("finger down, nobody wants the tilt", 20000); double alone = worstWait / 1e6; finger = false; run(1000);
 a->setProperties(interval(33334)); run(1000); double up = part("no finger", 20000); CHECK(up > 25);
 finger = true; run(300); double down = part("finger down", 20000); if (share) CHECK(down > 15 && worstWait / 1e6 < alone + 2.5); else CHECK(down == 0);
 double tap = 0; { size_t p = packets.size(); for (int i = 0; i < 40; i++) { finger = i & 1; run(250); } tap = (packets.size() - p) / 10.0; } printf(" tapping, 2 times a second: tilt %.1f a second\n", tap); if (share) CHECK(tap > 15);
 finger = true; lossy = 20; run(300); part("finger down, 20 % of the replies lost", 20000); printf(" longest gap so far %u ms\n", a->longestGap); if (share) CHECK(worstWait / 1e6 < alone + 8 && a->longestGap < 500); lossy = 0;
 finger = false; run(1500); part("no finger again", 20000);
 printf(" light sensor: %d readings, at most %d ms late\n", lightReads, lightLate); CHECK(lightLate < 400 || !share);
 a->command(false, text, 512); CHECK(strlen(text) < 419); printf("%s", text); return 0; }
