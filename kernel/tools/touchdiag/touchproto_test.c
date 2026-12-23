/* Host test for touchproto.h. cc -Wall -Werror -o t touchproto_test.c && ./t */
#include <stdio.h>
#include "touchproto.h"

static int fails;
#define CHECK(c) do { if (!(c)) { printf("FAIL %s:%d %s\n", __FILE__, __LINE__, #c); fails++; } } while (0)

int main(void)
{
	struct leo_ts_report r;
	/* one contact: x = 0x123, y = 0x345 -> buf1 = 0x13, buf2 = 0x23, buf3 = 0x45 */
	uint8_t one[9] = {0x5A, 0x13, 0x23, 0x45, 0, 0, 0, 0, 1u << 1};
	uint8_t two[9] = {0x5A, 0x00, 0x06, 0x06, 0x23, 0x40, 0xB8, 2u << 1};
	uint8_t none[9] = {0x5A, 0, 0, 0, 0, 0, 0, 0, 0};
	uint8_t bad[9] = {0x55, 0, 0, 0, 0, 0, 0, 0, 2};
	uint8_t three[9] = {0x5A, 0, 0, 0, 0, 0, 0, 0, 3u << 1};

	CHECK(leo_ts_decode(one, &r) == 1);
	CHECK(r.count == 1 && r.x[0] == 0x123 && r.y[0] == 0x345);
	two[8] = 2u << 1;
	CHECK(leo_ts_decode(two, &r) == 1);
	CHECK(r.count == 2 && r.x[0] == 6 && r.y[0] == 6);
	CHECK(r.x[1] == 0x240 && r.y[1] == 0x3B8);
	CHECK(leo_ts_decode(none, &r) == 1 && r.count == 0);
	CHECK(leo_ts_decode(bad, &r) == 0);
	CHECK(leo_ts_decode(three, &r) == 1 && r.count == 2 && r.raw_count == 3);

	CHECK(leo_ts_scale(0, LEO_TS_X_MIN, LEO_TS_X_MAX, 480) == 0);
	CHECK(leo_ts_scale(6, LEO_TS_X_MIN, LEO_TS_X_MAX, 480) == 0);
	CHECK(leo_ts_scale(576, LEO_TS_X_MIN, LEO_TS_X_MAX, 480) == 479);
	CHECK(leo_ts_scale(4000, LEO_TS_X_MIN, LEO_TS_X_MAX, 480) == 479);
	CHECK(leo_ts_scale(952, LEO_TS_Y_MIN, LEO_TS_Y_MAX, 800) == 799);
	CHECK(leo_ts_scale(479, LEO_TS_Y_MIN, LEO_TS_Y_MAX, 800) == 399);
	CHECK(LEO_TS_ADDR_2A == 0x15 && LEO_TS_ADDR_B8 == 0x5C && LEO_TS_ADDR_68 == 0x34);
	printf(fails ? "touchproto: %d failures\n" : "touchproto: all checks passed\n", fails);
	return fails != 0;
}
