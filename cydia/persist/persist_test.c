/* PC test of leo_persist.c: power cuts at random points, torn sectors, writes and
 * reads in between while the writer has given the lock away.  persist_test SEED RUNS */
#include "leo_persist.h"
#include <setjmp.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define CHECK(x) do { if (!(x)) { printf("FAILED line %d: %s (seed %u run %u)\n", __LINE__, #x, seed0, run_no); exit(1); } } while (0)
enum { BASE = 300, VOLUME = 1300, SLOTS_MAX = 900, ARENA = 24, LIMIT = 60, PRISTINE = 5, GUARD_AT = 40, GUARD_N = 7 };
enum { CHUNKS = 3, MAP = 3, PRI = MAP + 2 * CHUNKS, GUA = PRI + 1, DATA = GUA + 1, FILE_MAX = DATA + SLOTS_MAX };
static uint8_t card[FILE_MAX * 4096], base[BASE * 4096], live[VOLUME * 4096], sealed[VOLUME * 4096], committed[VOLUME * 4096], made[VOLUME * 4096], got[VOLUME * 4096];
static uint32_t map[VOLUME], hash[64];
static uint8_t used[SLOTS_MAX / 8 + 1], arena[ARENA * 4096];
static struct leo_persist_page pages[ARENA];
static struct leo_persist_change changes[LIMIT];
static struct leo_persist_guard guards[512];
static struct leo_persist p;
static uint32_t rng, seed0, run_no, slots, file_pages, touched, life, runs;
static long cut_after;            /* sectors until the power goes; < 0 = never */
static int locked = 1, mixing;
static jmp_buf dead;
static unsigned long cuts, torn, interleaved, commits, fulls, old_state, new_state, supers;

static uint32_t rnd(uint32_t n) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng % n; }
static void fill(uint8_t *b, uint32_t n) { while (n--) *b++ = (uint8_t)rnd(256); }

static int c_read(void *x, uint32_t s, uint32_t n, void *b) { (void)x; CHECK(s + n <= file_pages * 8); memcpy(b, card + s * 512, n * 512); return 0; }
static int b_read(void *x, uint32_t s, uint32_t n, void *b) { (void)x; CHECK(s + n <= BASE * 8); memcpy(b, base + s * 512, n * 512); return 0; }
static int c_write(void *x, uint32_t s, uint32_t n, const void *b)
{
	(void)x;
	CHECK(s + n <= file_pages * 8);
	for (uint32_t i = 0; i < n; i++) {
		if (cut_after >= 0 && cut_after-- == 0) {
			if (rnd(2)) {                         /* the sector being written: half new, or rubbish */
				uint32_t k = rnd(3) ? rnd(512) : 512;   /* 512: written, but nobody was told */
				memcpy(card + (s + i) * 512, (const uint8_t *)b + i * 512, k);
				if (rnd(2)) fill(card + (s + i) * 512 + k, 512 - k);
				torn++;
			}
			cuts++;
			longjmp(dead, 1);
		}
		memcpy(card + (s + i) * 512, (const uint8_t *)b + i * 512, 512);
	}
	/* a superblock is complete, but the power goes before anyone is told */
	if (cut_after >= 0 && s < 16 && n == 8 && !rnd(6)) { cuts++; supers++; longjmp(dead, 1); }
	return 0;
}
static int put(uint32_t s, uint32_t n)       /* like the file system: one request, sector by sector */
{
	uint8_t b[512];
	for (uint32_t i = 0; i < n; i++) {
		int r;
		uint32_t keep = rng;
		fill(b, 512);
		r = leo_persist_write(&p, s + i, b);
		if (r) { rng = keep ^ 0x5a5a5a5a; if (!rng) rng = 1; return r; }
		memcpy(live + (s + i) * 512, b, 512);
	}
	return 0;
}
static uint32_t place(void)
{
	uint32_t s, page;
	do { page = rnd(3) ? rnd(touched) : rnd(VOLUME); s = page * 8 + rnd(8); } while (page + 3 > GUARD_AT && page < GUARD_AT + GUARD_N);
	return s;
}
static void compare(void)
{
	uint32_t s = rnd(VOLUME * 8 - 64), n = 1 + rnd(64);
	CHECK(!leo_persist_read(&p, s, n, got));
	CHECK(!memcmp(got, live + s * 512, n * 512));
}
static void c_lock(void *x) { (void)x; CHECK(!locked); locked = 1; }
static void c_unlock(void *x)
{
	(void)x;
	CHECK(locked);
	if (mixing) for (uint32_t k = rnd(4); k--; interleaved++) {
		uint32_t s = place();
		if (rnd(3)) (void)put(s, 1 + rnd(s + 16 < VOLUME * 8 ? 16 : 1)); else compare();
	}
	locked = 0;
}
static const struct leo_persist_io io = { 0, c_read, c_write, b_read, c_lock, c_unlock };

static void make(void)                       /* what the PC tool does */
{
	struct leo_persist_super s;
	struct leo_persist_chunk c;
	struct leo_persist_pristine q[341];
	struct leo_persist_guard g = { GUARD_AT, GUARD_N };
	uint32_t i;
	memset(card, 0xee, sizeof card);
	fill(base, sizeof base);
	memset(made, 0, sizeof made);
	memcpy(made, base, sizeof base);
	memset(&s, 0, sizeof s);
	memcpy(s.magic, "HD2PERS1", 8);
	s.version = 1; s.bytes = 4096; s.generation = 1;
	fill(s.nonce, 16);
	s.file_pages = file_pages; s.base_pages = BASE; s.volume_pages = VOLUME; s.chunks = CHUNKS; s.map_start = MAP; s.data_start = DATA; s.slots = slots;
	s.base_id = 77; s.place_crc = 99; s.pristine_start = PRI; s.pristine_count = PRISTINE; s.guard_start = GUA; s.guard_count = 1;
	s.guard_crc = leo_persist_crc(0, &g, 8);
	memcpy(card + GUA * 4096, &g, 8);
	memset(&c, 0, sizeof c);
	for (i = 0; i < PRISTINE; i++) {
		q[i].page = i; q[i].slot = i;
		fill(made + i * 4096, 4096);
		memcpy(card + (DATA + i) * 4096, made + i * 4096, 4096);
		c.entry[i].slot = i + 1;
		c.entry[i].crc = q[i].crc = leo_persist_crc(0, made + i * 4096, 4096);
	}
	memcpy(card + PRI * 4096, q, sizeof q);
	c.magic = 0x4b4e4843; c.generation = 1; c.nonce = leo_persist_crc(0, s.nonce, 16);
	c.crc = leo_persist_crc(0, &c, 4096);
	memcpy(card + MAP * 4096, &c, 4096);
	s.present[0] = 1;
	s.crc = leo_persist_crc(0, &s, 4092);
	memcpy(card, &s, 4096);
	memcpy(card + 4096, &s, 4096);
	memcpy(live, made, sizeof made);
	memcpy(sealed, made, sizeof made);
	memcpy(committed, made, sizeof made);
}
static int start(int mode)
{
	int r = leo_persist_probe(&p, &io, file_pages, BASE, 77, 99);
	if (r) return r;
	p.map = map; p.used = used; p.arena = arena; p.pages = pages; p.hash = hash; p.changes = changes; p.guards = guards;
	p.page_count = ARENA; p.hash_size = 64; p.change_limit = LIMIT;
	p.keep = run_no % 3 ? 26 : 0;       /* more than page_count, or the old way */
	return leo_persist_open(&p, mode);
}
static int same(const uint8_t *want) { CHECK(!leo_persist_read(&p, 0, VOLUME * 8, got)); return !memcmp(got, want, sizeof made); }
static void count_slots(void)                /* no slot is lost or used twice */
{
	static uint8_t seen[SLOTS_MAX];
	uint32_t i, n = 0;
	memset(seen, 0, sizeof seen);
	for (i = 0; i < PRISTINE; i++) { seen[i] = 1; n++; }
	for (i = 0; i < VOLUME; i++) if (map[i]) { CHECK(map[i] <= slots); if (map[i] > PRISTINE) { CHECK(!seen[map[i] - 1]); seen[map[i] - 1] = 1; n++; } }
	CHECK(p.free_slots == slots - n);
	for (i = 0; i < slots; i++) CHECK((used[i / 8] >> (i % 8) & 1) == seen[i]);
}
static void seal(void) { if (!p.sealing && !leo_persist_seal(&p)) memcpy(sealed, live, sizeof live); }
static void step(int spill)
{
	int was = p.sealing, r;      /* when step() seals by itself it does nothing else, so live is that state */
	uint64_t done = p.commits;
	r = leo_persist_step(&p, spill);
	if (!was && p.sealing) memcpy(sealed, live, sizeof live);
	CHECK(r == 0 || r == LEO_PERSIST_IDLE);
	if (p.commits != done) { memcpy(committed, sealed, sizeof live); commits++; }
}
static void one_life(void)
{
	uint32_t n = 50 + rnd(600);
	mixing = 1;
	while (n--) {
		uint32_t k = rnd(10);
		if (k < 5) {
			uint32_t s = place();
			int r = put(s, 1 + rnd(s + 16 < VOLUME * 8 ? 16 : 1)), tries = 0;
			if (r == LEO_PERSIST_FULL) { fulls++; CHECK(!p.change_count && !p.sealing && p.full); }
			else if (p.full) CHECK(r == LEO_PERSIST_IO);   /* nothing more in this start */
			else while (r) {                      /* like the kernel: wait for the writer */
				CHECK(r == LEO_PERSIST_BUSY && ++tries < 5000);
				step(1);
				r = leo_persist_write(&p, s, live + s * 512);
				if (p.full) break;
			}
		} else if (k < 8) step(rnd(2));
		else if (k == 8) compare();
		else if (!rnd(6)) seal();
	}
	mixing = 0;
}

int main(int argc, char **argv)
{
	int r;
	runs = argc > 2 ? (uint32_t)atoi(argv[2]) : 300;
	seed0 = argc > 1 ? (uint32_t)atoi(argv[1]) : 1;
	for (run_no = 0; run_no < runs; run_no++) {
		rng = seed0 * 7919 + run_no * 104729 + 1;
		slots = rnd(4) ? SLOTS_MAX : 60 + rnd(100);         /* sometimes too small: the full case */
		touched = rnd(3) ? 100 : VOLUME;
		file_pages = DATA + slots;
		make();
		cut_after = -1;
		for (life = 0; life < 6; life++) {
			int again = 0;
			uint64_t before;
			locked = 1; mixing = 0;
			if (!setjmp(dead)) {
				if (life) cut_after = rnd(6) ? rnd(1200) : rnd(20);     /* also cuts during the start */
				r = start(LEO_PERSIST_MODE_ON);
				CHECK(r == 0 || r == LEO_PERSIST_UNSETTLED);
				if (!r) { memcpy(live, committed, sizeof live); CHECK(same(committed)); count_slots(); if (rnd(4)) CHECK(!leo_persist_settled(&p)); one_life(); }
			}
			/* the power is gone (or was never there); what is on the card now? */
			before = p.super.generation;
			cut_after = -1; locked = 1; mixing = 0;
			r = start(LEO_PERSIST_MODE_ON);
			if (r == LEO_PERSIST_UNSETTLED) { again = 1; r = start(LEO_PERSIST_MODE_ON); }
			(void)again; (void)before;
			CHECK(r == 0);
			if (same(committed)) old_state++;
			else { CHECK(same(sealed)); new_state++; memcpy(committed, sealed, sizeof sealed); }
			count_slots();
			CHECK(!leo_persist_settled(&p));
			memcpy(live, committed, sizeof live);
		}
		/* a clean end keeps everything */
		cut_after = -1;
		/* however full it is: after the next start what is there can still be changed, keep pages of it in one go */
		if (p.keep && !start(LEO_PERSIST_MODE_ON)) {
			uint32_t before = p.free_slots;               /* an unsettled life may have used the kept ones */
			CHECK(!leo_persist_settled(&p));
			for (uint32_t s = 0, tries; s < VOLUME; s++) {
				uint8_t b[512];
				if (s >= GUARD_AT && s < GUARD_AT + GUARD_N) continue;
				fill(b, 512);
				for (tries = 0; (r = leo_persist_write(&p, s * 8, b)) == LEO_PERSIST_BUSY; step(1)) CHECK(++tries < 5000);
				if (r) { CHECK(p.full && p.free_slots + PRISTINE >= (before < p.keep ? before : p.keep))   /* slots of pristine pages never come back */; break; }
				memcpy(live + s * 4096, b, 512);
			}
			seal(); while (p.sealing) step(0);
			seal(); while (p.sealing) step(0);
			CHECK(!start(LEO_PERSIST_MODE_ON));       /* not settled: like the journal being played back */
			if (p.free_slots >= p.keep) for (uint32_t s = VOLUME, n = 0; s-- && n < p.keep;) if (!map[s] && !(s >= GUARD_AT && s < GUARD_AT + GUARD_N)) {
				uint8_t b[512];
				fill(b, 512);
				while ((r = leo_persist_write(&p, s * 8, b)) == LEO_PERSIST_BUSY) step(1);
				CHECK(!r);
				memcpy(live + s * 4096, b, 512);
				n++;
			}
			seal(); while (p.sealing) step(0);
			CHECK(!leo_persist_settled(&p));
		}
		for (int k = 0; k < 20; k++) (void)put(place(), 1);
		seal();
		while (p.sealing) step(0);
		seal();
		while (p.sealing) step(0);
		CHECK(!start(LEO_PERSIST_MODE_ON) && same(live));
		count_slots();
		/* sealed files */
		CHECK(leo_persist_write(&p, GUARD_AT * 8, base) == LEO_PERSIST_GUARDED && leo_persist_write(&p, (GUARD_AT + GUARD_N) * 8 - 1, base) == LEO_PERSIST_GUARDED);
		CHECK(leo_persist_write(&p, (VOLUME * 8), base) == LEO_PERSIST_RANGE);
		/* three starts that do not settle */
		CHECK(!leo_persist_settled(&p));
		for (int k = 0; k < 3; k++) CHECK(!start(LEO_PERSIST_MODE_ON));
		CHECK(start(LEO_PERSIST_MODE_ON) == LEO_PERSIST_UNSETTLED && !start(LEO_PERSIST_MODE_ON) && same(live));
		/* an old commit that holds a sealed file's page is refused */
		{
			uint32_t home = p.super.home[0] & 1, at = (MAP + home) * 4096;
			struct leo_persist_chunk c;
			memcpy(&c, card + at, 4096);
			CHECK(!c.entry[GUARD_AT].slot);
			for (uint32_t k = 0; k < 508; k++) if (c.entry[k].slot > PRISTINE) { c.entry[GUARD_AT] = c.entry[k]; memset(&c.entry[k], 0, 8); break; }
			if (c.entry[GUARD_AT].slot) {
				uint8_t keep[4096];
				memcpy(keep, card + at, 4096);
				c.crc = 0; c.crc = leo_persist_crc(0, &c, 4096);
				memcpy(card + at, &c, 4096);
				CHECK(start(LEO_PERSIST_MODE_ON) == LEO_PERSIST_DAMAGED);
				memcpy(card + at, keep, 4096);
			}
			card[at + 100] ^= 1;
			CHECK(start(LEO_PERSIST_MODE_ON) == LEO_PERSIST_DAMAGED);
			card[at + 100] ^= 1;
		}
		/* start empty, with the power going away on the way there */
		CHECK(!start(LEO_PERSIST_MODE_ON) && !leo_persist_settled(&p));
		locked = 1;
		if (!setjmp(dead)) { cut_after = rnd(60); (void)start(LEO_PERSIST_MODE_EMPTY); }
		cut_after = -1;
		CHECK(!start(LEO_PERSIST_MODE_ON) && (same(live) || same(made)));
		CHECK(!start(LEO_PERSIST_MODE_EMPTY) && same(made));
		CHECK(!start(LEO_PERSIST_MODE_ON) && same(made));
		count_slots();
		/* others */
		CHECK(leo_persist_probe(&p, &io, file_pages, BASE, 78, 99) == LEO_PERSIST_BASE && leo_persist_probe(&p, &io, file_pages, BASE, 77, 98) == LEO_PERSIST_PLACE);
		card[(p.super.generation & 1) * 4096 + 50] ^= 4;    /* newest superblock damaged: the one before it */
		CHECK(leo_persist_probe(&p, &io, file_pages, BASE, 77, 99) == LEO_PERSIST_OK);
		card[50] ^= 8; card[4096 + 50] ^= 8;
		CHECK(leo_persist_probe(&p, &io, file_pages, BASE, 77, 99) == LEO_PERSIST_NOT_OURS);
	}
	printf("%u runs OK: %lu power cuts (%lu with a torn sector), %lu commits, %lu interleaved calls, %lu times full; after a cut: %lu old state, %lu new state (%lu cuts right behind a superblock)\n",
	    runs, cuts, torn, commits, interleaved, fulls, old_state, new_state, supers);
	return 0;
}
