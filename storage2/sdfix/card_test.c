/* A small SD card and controller behind leo_sdcc.c, with the errors a real one can have. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "leo_sdcc.h"
#define SECTORS (4096U)               /* 2 MB, SDHC */
static unsigned char disk[SECTORS][512];
static unsigned long long now;
static unsigned reg[64], fifo[128 * 128], head, tail, resp[4], state, ident, powered = 1, clockmask, swapped;
static unsigned long long busy_until;
static unsigned writing, wrote, waddr, mail[8];
static unsigned char wbuf[512];
/* faults: counted down on use */
static int fail_write_timeout, fail_write_crc, fail_read, fail_multi, busy_after_write, dead_until_power, dead, dead_restarts, mute;
static unsigned long resets, powerups, writes;
static int bad_sector = -1;

static void put_sector(unsigned s) { for (int i = 0; i < 128; i++) { unsigned w; memcpy(&w, disk[s] + 4 * i, 4); fifo[tail++] = w; } }
static unsigned status(void)
{
	unsigned s = reg[1];
	if (head < tail) { s |= 1U << 21; if (tail - head >= 8) s |= 1U << 15; if (tail - head >= 16) s |= 1U << 17; s |= 1U << 13; }
	if (writing) s |= (1U << 14) | (1U << 18) | (wrote < 128 ? 1U << 12 : 0);
	else s |= 1U << 18;
	return s;
}
static void command(unsigned v)
{
	unsigned cmd = v & 63, arg = reg[2], r1 = (state << 9) | (1U << 8);
	if (!(v & (1U << 10))) return;
	if (dead || mute || !powered) { reg[1] |= 1U << 2; return; }
	if (now < busy_until) { r1 = 7U << 9; if (cmd != 13 && cmd != 0) { reg[1] |= 1U << 2; return; } }
	resp[0] = r1;
	switch (cmd) {
	case 0: state = 0; ident = 0; resets++; head = tail = 0; if (dead_restarts) { dead_restarts--; mute = 1; } reg[1] |= 1U << 7; return;
	case 8: resp[0] = arg; break;
	case 55: resp[0] = r1 | 32; break;
	case 41: resp[0] = 0xc0ff8000U | 0x10000U; if (now < busy_until) resp[0] &= ~(1U << 31); reg[1] |= 1U; return;
	case 2: resp[0] = 0x03534453 + swapped; resp[1] = 1; resp[2] = 2; resp[3] = 3; state = 2; break;
	case 3: resp[0] = 0x12340000U | 0x500; state = 3; break;
	case 9: resp[0] = 0x400e0032; resp[1] = 0x5b590000; resp[2] = ((SECTORS / 1024 - 1) << 16) | 0x7f80; resp[3] = 0x0a404000; break;
	case 7: state = 4; reg[1] |= 1U << 23; break;
	case 13: break;
	case 12: head = tail; reg[1] &= ~(1U << 8); break;
	case 17: case 18: {
		unsigned n = reg[10] / 512;
		if (cmd == 17 ? fail_read > 0 : fail_multi > 0) { if (cmd == 17) fail_read--; else fail_multi--; reg[1] |= 1U << 3 | 1U << 6; return; }
		head = tail = 0;
		for (unsigned i = 0; i < n; i++) { if ((int)(arg + i) == bad_sector) { reg[1] |= 1U << 1 | 1U << 6; return; } put_sector(arg + i); }
		reg[12] = 0; reg[1] |= 1U << 8; break; }
	case 24: writing = 1; wrote = 0; waddr = arg; break;
	default: printf("command %u?\n", cmd); exit(1);
	}
	reg[1] |= 1U << 6;
}
static unsigned rd(void *q, unsigned r, unsigned o)
{
	(void)q; now += 200;
	if (r == LEO_CLOCK) return clockmask;
	if (r != LEO_SDCC) return mail[0];
	if (o == 0x34) return status();
	if (o == 0x80) return head < tail ? fifo[head++] : 0;
	if (o >= 0x14 && o < 0x24) return resp[(o - 0x14) / 4];
	return reg[o / 4 + (o == 4 ? 20 : 0)];
}
static void wr(void *q, unsigned r, unsigned o, unsigned v)
{
	(void)q; now += 200;
	if (r == LEO_CLOCK) { clockmask = v; return; }
	if (r != LEO_SDCC) return;
	if (o == 0x38) { reg[1] &= ~v; return; }
	if (o == 8) { reg[2] = v; return; }
	if (o == 0x28) { reg[10] = v; reg[12] = v; return; }
	if (o == 4) { reg[21] = v; return; }
	if (o == 0x0c) { command(v); return; }
	if (o == 0x2c && !(v & 1)) { writing = 0; return; }
	if (o == 0x80 && writing && wrote < 128) {
		memcpy(wbuf + 4 * wrote, &v, 4);
		if (++wrote == 128) {
			reg[12] = 0; writes++;
			if (fail_write_crc > 0) { fail_write_crc--; reg[1] |= 1U << 1; return; }
			memcpy(disk[waddr], wbuf, 512); reg[1] |= 1U << 8; writing = 0;
			busy_until = now + 500000;
			if (busy_after_write) { busy_until = now + busy_after_write * 1000000ULL; busy_after_write = 0; }
			if (fail_write_timeout > 0) { fail_write_timeout--; busy_until = now + 8000000000ULL; }
			if (dead_until_power) { dead_until_power = 0; dead = 1; }
		}
	}
}
static unsigned long long clk(void *q) { (void)q; return now; }
static int wait_us(void *q, unsigned us) { (void)q; now += us * 1000ULL; return 1; }
static int rpc(void *q, unsigned cmd, unsigned *a, unsigned *b, unsigned *st)
{
	(void)q; *st = 3; mute = 0;
	if (cmd == 30 && *a == 23) { if (*b == 0) { powered = 0; busy_until = 0; } else if (!powered) { powered = 1; dead = 0; powerups++; } }
	return LEO_SD_OK;
}
static struct leo_sd_card c;
static unsigned buf[128 * 128], ref[16 * 128];
static int bad;
#define CHECK(x) do { if (!(x)) { printf("  WRONG line %d: %s\n", __LINE__, #x); bad++; } } while (0)
static void boot(void)
{
	struct leo_sd_io io = { 0, rd, wr, clk, wait_us, 3000000U, rpc, 0, 0 };
	memset(reg, 0, sizeof reg); head = tail = writing = 0; powered = 1; dead = mute = 0; swapped = 0; busy_until = 0; bad_sector = -1;
	fail_write_timeout = fail_write_crc = fail_read = fail_multi = busy_after_write = dead_until_power = dead_restarts = 0;
	resets = powerups = writes = 0;
	for (unsigned i = 0; i < SECTORS; i++) for (int k = 0; k < 512; k++) disk[i][k] = (unsigned char)(i * 7 + k * 13 + (i >> 8));
	leo_sd_init(&c, &io);
	int r = leo_sd_start(&c); if (r) { printf("start %d stage %u cmd %u\n", r, c.stage, c.command); exit(1); }
	r = leo_sd_read_sector(&c, 0, (unsigned char *)buf); if (!r) r = leo_sd_transfer_clock(&c, (unsigned char *)buf);
	if (!r) r = leo_sd_fast_setup(&c, ref, buf, 16);
	if (r || !c.multi_block_ok) { printf("setup %d stage %u multi %d\n", r, c.stage, c.multi_block_ok); exit(1); }
}
static int reads_ok(void)
{
	int r = leo_sd_read_sector(&c, 100, (unsigned char *)buf);
	if (r || memcmp(buf, disk[100], 512)) return 0;
	r = leo_sd_read_sectors(&c, 200, 64, buf);
	return !r && !memcmp(buf, disk[200], 64 * 512);
}
int main(void)
{
	setvbuf(stdout, 0, _IONBF, 0);
	unsigned char w[512]; memset(w, 0x5a, 512);
	unsigned long long t;
#define CASE(s) boot(); printf("%s\n", s); t = now
#define TOOK() printf("  took %llu ms, resets %lu, power %lu, errors %u back %u not %u\n", (now - t) / 1000000, resets, powerups, c.errors, c.recoveries, c.recover_failed)
	CASE("no error"); CHECK(!leo_sd_write_sector(&c, 300, w) && !memcmp(disk[300], w, 512)); CHECK(reads_ok()); CHECK(!c.errors); TOOK();
	CASE("card busy 3 s after a write"); busy_after_write = 3000; CHECK(!leo_sd_write_sector(&c, 300, w)); CHECK(!c.errors); CHECK(reads_ok()); TOOK();
	CASE("card stuck busy after a write (8 s)"); fail_write_timeout = 1; CHECK(!leo_sd_write_sector(&c, 300, w)); CHECK(!memcmp(disk[300], w, 512)); CHECK(reads_ok()); CHECK(c.errors == 1); TOOK();
	CASE("one write with a bus error"); fail_write_crc = 1; CHECK(!leo_sd_write_sector(&c, 300, w)); CHECK(!memcmp(disk[300], w, 512)); CHECK(reads_ok()); TOOK();
	CASE("every write fails: writing given up, reading goes on"); fail_write_crc = 100;
	for (int i = 0; i < 5; i++) CHECK(leo_sd_write_sector(&c, 300, w)); CHECK(writes == 4); CHECK(reads_ok()); CHECK(!c.faulted); TOOK();
	CASE("card silent after a write until its supply is switched"); dead_until_power = 1; CHECK(!leo_sd_write_sector(&c, 300, w)); CHECK(powerups == 1); CHECK(reads_ok()); TOOK();
	CASE("one single read fails"); fail_read = 1; CHECK(reads_ok()); CHECK(c.errors == 1); TOOK();
	CASE("one multi read fails"); fail_multi = 1; CHECK(reads_ok()); CHECK(c.multi_block_ok); TOOK();
	CASE("all multi reads fail: single reads take over"); fail_multi = 1000; CHECK(reads_ok()); CHECK(!c.multi_block_ok); TOOK();
	CASE("one unreadable sector does not cost the others"); bad_sector = 500; CHECK(leo_sd_read_sector(&c, 500, (unsigned char *)buf)); CHECK(!c.faulted); CHECK(reads_ok()); TOOK();
	CASE("4 resets fail: later revive"); fail_write_crc = 1; dead_restarts = 4; CHECK(leo_sd_write_sector(&c, 300, w)); CHECK(c.faulted); CHECK(!reads_ok());
	CHECK(!leo_sd_revive(&c, (unsigned char *)buf)); CHECK(reads_ok()); CHECK(!leo_sd_write_sector(&c, 301, w)); TOOK();
	CASE("another card is refused"); fail_write_crc = 1; swapped = 1; CHECK(leo_sd_write_sector(&c, 300, w)); CHECK(c.card_changed && c.faulted); CHECK(leo_sd_revive(&c, (unsigned char *)buf)); CHECK(writes == 1); TOOK();
	CASE("forced failures as in the emulator: kind 1"); c.test_kind = 1; c.test_count = 1; c.test_skip = 2;
	for (int i = 0; i < 4; i++) CHECK(!leo_sd_write_sector(&c, 300 + i, w)); CHECK(c.errors == 1); CHECK(reads_ok()); TOOK();
	CASE("kind 3, 4 resets"); c.test_kind = 3; c.test_count = 4; c.test_skip = 1;
	CHECK(!leo_sd_write_sector(&c, 300, w)); CHECK(leo_sd_write_sector(&c, 301, w)); CHECK(c.faulted); CHECK(!leo_sd_revive(&c, (unsigned char *)buf)); CHECK(reads_ok()); TOOK();
	CASE("kind 2 and 4"); c.test_kind = 2; c.test_count = 2; CHECK(reads_ok()); c.test_kind = 4; c.test_count = 1; CHECK(reads_ok()); CHECK(c.errors >= 2); TOOK();
	puts(bad ? "FAILED" : "ALL OK"); return bad != 0;
}
