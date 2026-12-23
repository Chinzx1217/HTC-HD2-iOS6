/*
 * HTC Leo Type2A touch packet decoding. Pure functions, shared by the
 * on-device diagnostic and the host test (touchproto_test.c).
 *
 * Source of every constant: HTC Leo Linux, arch/arm/mach-msm/board-htcleo-ts.c
 * (Cotulla, GPL-2.0), tytung/android_kernel_htcleo-2.6.32 branch kitkat:
 *   - device address TYPE_2A_DEVID = 0x2A >> 1 = 0x15
 *   - ID read: 4 bytes without register address, bt[0] == 0x55
 *   - enable write: D0 00 01
 *   - report: 9 bytes, buf[0] == 0x5A, count = (buf[8] >> 1) & 3 (clamped to 2)
 *   - point n: x = buf[2+3n] | (buf[1+3n] & 0xF0) << 4,
 *              y = buf[3+3n] | (buf[1+3n] & 0x0F) << 8
 *   - calibration: x 6..576, y 6..952
 */
#ifndef LEO_TOUCHPROTO_H
#define LEO_TOUCHPROTO_H
#include <stdint.h>

#define LEO_TS_ADDR_2A   0x15u
#define LEO_TS_ADDR_B8   (0xB8u >> 1)
#define LEO_TS_ADDR_68   (0x68u >> 1)
#define LEO_TS_ID_MAGIC  0x55u
#define LEO_TS_PKT_MAGIC 0x5Au
#define LEO_TS_PKT_BYTES 9u
#define LEO_TS_X_MIN 6u
#define LEO_TS_X_MAX 576u
#define LEO_TS_Y_MIN 6u
#define LEO_TS_Y_MAX 952u

struct leo_ts_report {
	uint32_t count;          /* contacts, 0..2 */
	uint32_t raw_count;      /* (buf[8] >> 1) & 3 before clamping */
	uint32_t x[2], y[2];     /* raw controller units */
};

/* Returns 1 for a valid report, 0 for a bad header. */
static inline int leo_ts_decode(const uint8_t *b, struct leo_ts_report *r)
{
	uint32_t n;
	if (b[0] != LEO_TS_PKT_MAGIC)
		return 0;
	r->raw_count = (b[8] >> 1) & 3u;
	r->count = r->raw_count > 2u ? 2u : r->raw_count;
	for (n = 0; n < 2; n++) {
		r->x[n] = b[2 + 3 * n] | ((uint32_t)(b[1 + 3 * n] & 0xF0u) << 4);
		r->y[n] = b[3 + 3 * n] | ((uint32_t)(b[1 + 3 * n] & 0x0Fu) << 8);
	}
	return 1;
}

/* Raw controller units -> panel pixel, clamped. */
static inline uint32_t leo_ts_scale(uint32_t v, uint32_t lo, uint32_t hi, uint32_t pixels)
{
	if (v < lo) v = lo;
	if (v > hi) v = hi;
	return ((v - lo) * (pixels - 1u)) / (hi - lo);
}
#endif
