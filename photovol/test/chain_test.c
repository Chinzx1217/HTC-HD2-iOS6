/* chain_test OPS SEED RUNS [slots-more]   the kernel's own vfs_journal.c on top of the unchanged leo_persist.c, with the power going away.
 *
 * OPS (gen.py) = a real journaled HFSX volume and, change by change, what saving and deleting pictures does to it.
 * Every change is one transaction of the journal. After every cut: start leo_persist from the card, let the journal play itself back, and then
 *   - all metadata must be exactly the state after one of the changes, never a mixture, and not older than the last one known to be on the card;
 *   - every picture that was on the card before must be there, byte for byte (unless a later change was about to delete it).
 * As in the kernel, leo_persist's writer runs between any two sectors, and buffers go out later and in another order than they were made. */
#include "compat.h"
#undef printf
#include <setjmp.h>
#include <stdarg.h>
#include <unistd.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "leo_persist.h"
#include "sys/disk.h"
struct journal;
struct journal *journal_create(vnode_t, off_t, off_t, vnode_t, size_t, int32_t, int32_t, void (*)(void *), void *);
struct journal *journal_open(vnode_t, off_t, off_t, vnode_t, size_t, int32_t, int32_t, void (*)(void *), void *);
void journal_close(struct journal *);
int journal_start_transaction(struct journal *), journal_end_transaction(struct journal *), journal_flush(struct journal *, boolean_t);
int journal_modify_block_start(struct journal *, buf_t), journal_modify_block_end(struct journal *, buf_t, void (*)(buf_t, void *), void *);

#define CHECK(x) do { if (!(x)) bad(#x, __LINE__); } while (0)
enum { ARENA_MAX = 512, OPS = 400, KEYS = 4096, FILES = 400 };
uint64_t mem_size = 448ULL << 20;
int pv_loud;
static uint32_t rng, seed0, run_no, life;
static jmp_buf dead;

/* ---- what gen.py wrote ---- */
struct op { uint32_t metas, file, gone, at; uint32_t *key; const uint8_t **now; uint32_t *len; const uint8_t *data; };
static uint8_t *volume, *ops_file;           /* the volume as made */
static uint32_t sectors, pages, jib_at, op_count, keys, key_at[KEYS], key_len[KEYS];
static uint64_t j_at, j_size;
static struct op ops[OPS];                   /* ops[k] turns state k into state k + 1 */
static const uint8_t *state[OPS + 1][KEYS];  /* contents of every metadata block in state k */
static struct { uint32_t at, len, born, gone; const uint8_t *data; } files[FILES];
static uint32_t file_count;

/* ---- counters ---- */
static unsigned long cuts, torn, commits, replays, moved, lost_changes, fulls, closes, checked, refused;

static void bad(const char *what, int line)
{
	fprintf(stdout, "FAILED line %d: %s (seed %u run %u life %u)\n", line, what, seed0, run_no, life);
	fflush(stdout);
	_exit(1);
}
void panic(const char *f, ...)
{
	va_list a;
	va_start(a, f);
	fprintf(stdout, "PANIC (seed %u run %u life %u) ", seed0, run_no, life);
	vfprintf(stdout, f, a);
	fflush(stdout);
	_exit(2);
}
static uint32_t rnd(uint32_t n) { rng ^= rng << 13; rng ^= rng >> 17; rng ^= rng << 5; return rng % n; }

/* ---- memory of one life: all of it is gone with the power ---- */
struct block { struct block *next, *prev; };
static struct block heap = { &heap, &heap };
void *pv_alloc(size_t n)
{
	struct block *b = malloc(n + sizeof(*b));
	CHECK(b);
	b->next = heap.next; b->prev = &heap; heap.next->prev = b; heap.next = b;
	memset(b + 1, 0xa5, n);
	return b + 1;
}
void pv_free(void *p)
{
	struct block *b = (struct block *)p - 1;
	if (!p) return;
	b->next->prev = b->prev; b->prev->next = b->next;
	free(b);
}
static void forget_all(void) { while (heap.next != &heap) pv_free(heap.next + 1); }

/* ---- the card with HD2DATA.BIN ---- */
static uint8_t *card;
static uint32_t file_pages, slots, map_pages, data_start;
static long cut_after;                       /* sectors until the power goes; < 0 = never */
static struct leo_persist p;
static uint32_t *map, hash[2048], arena_pages;
static uint8_t *used, arena[ARENA_MAX * 4096];
static struct leo_persist_page page_list[ARENA_MAX];
static struct leo_persist_change changes[ARENA_MAX * 3];
static struct leo_persist_guard guards[512];
static int c_read(void *x, uint32_t s, uint32_t n, void *b) { (void)x; CHECK(s + n <= file_pages * 8); memcpy(b, card + (size_t)s * 512, n * 512); return 0; }
static int b_read(void *x, uint32_t s, uint32_t n, void *b) { (void)x; CHECK(s + n <= sectors); memcpy(b, volume + (size_t)s * 512, n * 512); return 0; }
static int c_write(void *x, uint32_t s, uint32_t n, const void *b)
{
	(void)x;
	CHECK(s + n <= file_pages * 8);
	for (uint32_t i = 0; i < n; i++) {
		if (cut_after >= 0 && cut_after-- == 0) {
			if (rnd(2)) {
				uint32_t k = rnd(3) ? rnd(512) : 512;
				memcpy(card + (size_t)(s + i) * 512, (const uint8_t *)b + i * 512, k);
				if (rnd(2)) while (k < 512) card[(size_t)(s + i) * 512 + k++] = (uint8_t)rnd(256);
				torn++;
			}
			cuts++;
			longjmp(dead, 1);
		}
		memcpy(card + (size_t)(s + i) * 512, (const uint8_t *)b + i * 512, 512);
	}
	return 0;
}
static void no_lock(void *x) { (void)x; }
static const struct leo_persist_io io = { 0, c_read, c_write, b_read, no_lock, no_lock };

/* ---- what is known to be on the card ---- */
static uint32_t in_journal, in_journal_sealed, safe;            /* number of changes */
static uint8_t written[FILES], written_sealed[FILES], file_safe[FILES];
static int full;
static void sealed_now(void) { in_journal_sealed = in_journal; memcpy(written_sealed, written, sizeof written); }
static void writer(int spill)
{
	int was = p.sealing, r;
	uint64_t done = p.commits;
	r = leo_persist_step(&p, spill);
	if (!was && p.sealing) sealed_now();
	CHECK(r == 0 || r == LEO_PERSIST_IDLE);
	if (p.commits != done) {
		commits++;
		safe = in_journal_sealed;
		for (uint32_t f = 0; f < file_count; f++) file_safe[f] |= written_sealed[f];
	}
}
static int disk(int write, uint64_t sector, uint32_t n, uint8_t *b)
{
	CHECK(n && sector + n <= sectors);
	if (!write) { CHECK(!leo_persist_read(&p, (uint32_t)sector, n, b)); return 0; }
	for (uint32_t i = 0; i < n; i++) {
		int r, tries = 0;
		while ((r = leo_persist_write(&p, (uint32_t)sector + i, b + i * 512)) == LEO_PERSIST_BUSY) { CHECK(++tries < 20000); writer(1); }
		if (r == LEO_PERSIST_FULL) { full = 1; fulls++; return 28; }
		if (r) { CHECK(r == LEO_PERSIST_IO && full); return 5; }
		if (!rnd(8)) writer(rnd(2));
		if (!rnd(400) && !p.sealing && !leo_persist_seal(&p)) sealed_now();
	}
	return 0;
}

/* ---- buffers, as bsd/vfs/vfs_bio.c does it, without the waiting ---- */
static struct vnode device = { "card" };
static buf_t cache[1 << 17], under_way[512];
static uint32_t under_ways;
static buf_t new_buf(int flags, daddr64_t blkno, uint32_t size, char *data)
{
	buf_t b = pv_alloc(sizeof(*b));
	memset(b, 0, sizeof(*b));
	b->flags = flags; b->vp = &device; b->blkno = b->lblkno = blkno; b->size = b->count = size; b->data = data;
	return b;
}
static void one_out(void)                    /* any of the writes under way arrives */
{
	uint32_t i = rnd(under_ways);
	buf_t b = under_way[i];
	void (*f)(buf_t, void *) = b->filter;
	under_way[i] = under_way[--under_ways];
	b->error = disk(1, (uint64_t)b->blkno, b->size / 512, (uint8_t *)b->data);
	b->filter = 0;
	if (f) f(b, b->filter_arg);
	if (b->flags & B_SHADOW) pv_free(b); else { b->flags &= ~B_ASYNC; buf_brelse(b); }
}
static void all_out(void) { while (under_ways) one_out(); }
void pv_sleep(void) { if (under_ways) { one_out(); return; } writer(1); }
buf_t alloc_io_buf(vnode_t v, int priv) { (void)v; (void)priv; return new_buf(0, 0, 0, 0); }
void free_io_buf(buf_t b) { pv_free(b); }
int VNOP_STRATEGY(buf_t b)
{
	while (under_ways && rnd(3)) one_out();
	b->error = disk(!(b->flags & B_READ), (uint64_t)b->blkno, b->count / 512, (uint8_t *)b->data);
	return 0;
}
int VNOP_IOCTL(vnode_t v, unsigned long c, void *d, int f, vfs_context_t x)
{
	(void)v; (void)f; (void)x;
	switch (c) {
	case DKIOCGETBLOCKSIZE: *(uint32_t *)d = 512; return 0;
	case DKIOCGETFEATURES: *(uint32_t *)d = 0; return 0;
	case DKIOCGETMAXBLOCKCOUNTREAD: case DKIOCGETMAXBLOCKCOUNTWRITE: *(int64_t *)d = 256; return 0;
	case DKIOCSYNCHRONIZECACHE: return 0;
	}
	return 25;
}
static void drop_buf(buf_t b) { if (cache[b->blkno] == b) cache[b->blkno] = 0; pv_free(b->data); pv_free(b); }
buf_t buf_getblk(vnode_t v, daddr64_t n, int size, int a, int c, int o)
{
	(void)v; (void)a; (void)c; (void)o;
	CHECK(n >= 0 && n < (1 << 17));
	if (cache[n] && cache[n]->size != (uint32_t)size) { CHECK(!(cache[n]->flags & (B_DELWRI | B_LOCKED))); drop_buf(cache[n]); }
	if (!cache[n]) cache[n] = new_buf(B_META, n, (uint32_t)size, pv_alloc((size_t)size));
	return cache[n];
}
int buf_meta_bread(vnode_t v, daddr64_t n, int size, void *cred, buf_t *out)
{
	int had = cache[n] && cache[n]->size == (uint32_t)size;
	(void)cred;
	*out = buf_getblk(v, n, size, 0, 0, 0);
	return had ? 0 : disk(0, (uint64_t)n, (uint32_t)size / 512, (uint8_t *)(*out)->data);
}
void buf_brelse(buf_t b) { if (b->flags & B_INVAL) drop_buf(b); }
void buf_bdwrite(buf_t b) { b->flags |= B_DELWRI; }
int VNOP_BWRITE(buf_t b)
{
	int e;
	all_out();                               /* an older write of the same block must not come after this one */
	e = disk(1, (uint64_t)b->blkno, b->size / 512, (uint8_t *)b->data);
	b->flags &= ~B_DELWRI;
	if (b->flags & B_NORELSE) b->flags &= ~B_NORELSE; else buf_brelse(b);
	return e;
}
void buf_bawrite(buf_t b)
{
	/* the real cache makes a second write of the same block wait for the first */
	for (uint32_t i = 0; i < under_ways; i++) if (under_way[i]->blkno == b->blkno) { all_out(); break; }
	while (under_ways >= 500) one_out();
	under_way[under_ways++] = b;
	if (!rnd(3)) one_out();
}
buf_t buf_create_shadow_priv(buf_t b, boolean_t force, uintptr_t storage, void *done, void *arg)
{
	(void)force; (void)done; (void)arg;
	return new_buf(B_SHADOW | B_META, b->blkno, b->size, (char *)storage);
}
void buf_setfilter(buf_t b, void (*f)(buf_t, void *), void *a, void (**of)(buf_t, void *), void **oa)
{
	if (of) *of = b->filter;
	if (oa) *oa = b->filter_arg;
	b->filter = f; b->filter_arg = a;
}

/* ---- starting ---- */
static int start_storage(void)
{
	int r = leo_persist_probe(&p, &io, file_pages, pages, 77, 99);
	if (r) return r;
	p.map = map; p.used = used; p.arena = arena; p.pages = page_list; p.hash = hash; p.changes = changes; p.guards = guards;
	p.page_count = arena_pages; p.hash_size = 2048; p.change_limit = arena_pages * 3;
#ifdef PV_KEEP
	p.keep = PV_KEEP;                           /* what the kernel sets to 4096 */
#endif
	if ((r = leo_persist_open(&p, LEO_PERSIST_MODE_ON)) == LEO_PERSIST_UNSETTLED) return start_storage();
	return r;
}
static void sync_metadata(void *x) { (void)x; if (under_ways) all_out(); }
static uint32_t be(const uint8_t *b) { return (uint32_t)b[0] << 24 | (uint32_t)b[1] << 16 | (uint32_t)b[2] << 8 | b[3]; }
static struct journal *mount_it(void)        /* as hfs_early_journal_init */
{
	static uint8_t jib[512];
	struct journal *j;
	int32_t buffer = rnd(3) ? (int32_t)(16384 << rnd(4)) : 0;
	memset(cache, 0, sizeof cache);
	under_ways = 0;
	CHECK(!disk(0, jib_at, 1, jib));
	if (be(jib) & 4) {
		j = journal_create(&device, (off_t)j_at, (off_t)j_size, &device, 512, 0, buffer, sync_metadata, 0);
		if (j) { jib[3] &= ~4; if (disk(1, jib_at, 1, jib)) return 0; }
	} else {
		j = journal_open(&device, (off_t)j_at, (off_t)j_size, &device, 512, 0, buffer, sync_metadata, 0);
		replays++;
	}
	return j;
}
static uint32_t which_state(uint32_t least, uint32_t most)
{
	static uint8_t b[65536];
	uint8_t fits[OPS + 1];
	memset(fits, 1, sizeof fits);
	for (uint32_t i = 0; i < keys; i++) {
		CHECK(!disk(0, key_at[i], key_len[i] / 512, b));
		for (uint32_t k = 0; k <= op_count; k++) if (fits[k] && (k && state[k][i] == state[k - 1][i] ? 0 : memcmp(b, state[k][i], key_len[i]))) fits[k] = 0;
			else if (k && state[k][i] == state[k - 1][i] && !fits[k - 1] && memcmp(b, state[k][i], key_len[i])) fits[k] = 0;
	}
	for (uint32_t k = most + 1; k-- > least;) if (fits[k]) return k;
	for (uint32_t k = 0; k <= op_count; k++) if (fits[k]) { fprintf(stdout, "state %u, expected %u..%u\n", k, least, most); CHECK(!"an older state"); }
	CHECK(!"metadata is a mixture of states");
	return 0;
}
static void check_files(uint32_t k, uint32_t begun)
{
	static uint8_t b[4 << 20];
	for (uint32_t f = 0; f < file_count; f++) {
		int same;
		if (files[f].born > k || files[f].gone <= begun) { file_safe[f] = written[f] = written_sealed[f] = 0; continue; }   /* not there, or (about to be) deleted: a later picture may lie in its place already. Also not through the commit under way */
		CHECK(!disk(0, files[f].at, files[f].len / 512, b));
		same = !memcmp(b, files[f].data, files[f].len);
		if (file_safe[f]) { CHECK(same); checked++; }
		written[f] = (uint8_t)same;
	}
}
static int write_file(uint32_t f)            /* cluster I/O: up to 128 KB at once */
{
	for (uint32_t o = 0; o < files[f].len; o += 131072) {
		uint32_t n = files[f].len - o < 131072 ? files[f].len - o : 131072;
		if (disk(1, files[f].at + o / 512, n / 512, (uint8_t *)(uintptr_t)files[f].data + o)) return 1;
	}
	written[f] = 1;
	return 0;
}

int main(int argc, char **argv)
{
	uint32_t *h, n, runs = argc > 3 ? (uint32_t)atoi(argv[3]) : 20;
	long more = argc > 4 ? atol(argv[4]) : 600;
	FILE *f = fopen(argv[1], "rb");
	uint8_t *q;
	setvbuf(stdout, 0, _IONBF, 0);
	pv_loud = getenv("PV_LOUD") != 0;
	seed0 = (uint32_t)atoi(argv[2]);
	CHECK(f && !fseek(f, 0, SEEK_END));
	n = (uint32_t)ftell(f);
	rewind(f);
	ops_file = malloc(n);
	CHECK(fread(ops_file, 1, n, f) == n);
	fclose(f);
	h = (uint32_t *)(void *)ops_file;            /* sectors, sector of the journal info block, journal at (2), size (2), changes, 0 */
	sectors = h[0]; pages = sectors / 8; jib_at = h[1]; memcpy(&j_at, h + 2, 8); memcpy(&j_size, h + 4, 8); op_count = h[6];
	CHECK(op_count < OPS && sectors <= (1 << 17));
	volume = ops_file + 512;
	q = volume + (size_t)sectors * 512;
	for (uint32_t k = 0; k < op_count; k++) {    /* metas, file or -1, gone or -1, data sector, data bytes; metas x (sector, bytes, contents); data */
		uint32_t w[5];
		memcpy(w, q, 20); q += 20;
		struct op *o = ops + k;
		o->metas = w[0]; o->file = w[1]; o->gone = w[2];
		o->key = malloc(4 * o->metas); o->now = malloc(sizeof(void *) * o->metas);
		for (uint32_t i = 0; i < o->metas; i++) {
			uint32_t v[2], s;
			memcpy(v, q, 8); q += 8;
			for (s = 0; s < keys && key_at[s] != v[0]; s++) { }
			if (s == keys) {
				CHECK(keys < KEYS);
				key_at[keys] = v[0]; key_len[keys] = v[1];
				for (uint32_t t = 0; t <= k; t++) state[t][keys] = volume + (size_t)v[0] * 512;
				keys++;
			}
			CHECK(key_len[s] == v[1]);
			o->key[i] = s; o->now[i] = q; q += v[1];
		}
		for (uint32_t s = 0; s < keys; s++) state[k + 1][s] = state[k][s];
		for (uint32_t i = 0; i < o->metas; i++) state[k + 1][o->key[i]] = o->now[i];
		if (o->file != ~0U) {
			CHECK(o->file == file_count && file_count < FILES);
			files[file_count].at = w[3]; files[file_count].len = w[4]; files[file_count].born = k + 1; files[file_count].gone = ~0U; files[file_count].data = q;
			file_count++; q += w[4];
		}
		if (o->gone != ~0U) files[o->gone].gone = k + 1;
	}
	CHECK(q == ops_file + n);
	for (uint32_t s = 0; s < keys; s++) for (uint32_t t = 0; t < op_count; t++) CHECK(state[t][s]);

	map_pages = (pages + LEO_PERSIST_CHUNK_ENTRIES - 1) / LEO_PERSIST_CHUNK_ENTRIES;
	data_start = 3 + 2 * map_pages;
	card = malloc((size_t)(data_start + pages + 4096) * 4096);
	map = malloc(pages * 4); used = malloc(pages + 4096);
	for (run_no = 0; run_no < runs; run_no++) {
		struct leo_persist_super s;
		static uint32_t done, begun, quiet;          /* static: they live through longjmp */
		done = begun = quiet = 0;
		rng = seed0 * 7919 + run_no * 104729 + 1;
		srandom(rng);
		arena_pages = 64U << rnd(4);
		slots = more >= 0 ? pages + (uint32_t)more : (uint32_t)-more + rnd((uint32_t)-more);
		file_pages = data_start + slots;
		memset(card, 0xee, (size_t)data_start * 4096);
		memset(&s, 0, sizeof s);
		memcpy(s.magic, "HD2PERS1", 8);
		s.version = 1; s.bytes = 4096; s.generation = 1; memset(s.nonce, (int)run_no, 16);
		s.file_pages = file_pages; s.base_pages = s.volume_pages = pages; s.chunks = map_pages; s.map_start = 3; s.pristine_start = s.guard_start = s.data_start = data_start;
		s.slots = slots; s.base_id = 77; s.place_crc = 99; s.guard_crc = leo_persist_crc(0, &s, 0);
		s.crc = leo_persist_crc(0, &s, 4092);
		memcpy(card, &s, 4096); memcpy(card + 4096, &s, 4096);
		safe = in_journal = 0;
		memset(written, 0, sizeof written); memset(file_safe, 0, sizeof file_safe);
		for (life = 0; done < op_count && life < 400 && quiet < 12; life++) {
			uint32_t before = done;
			struct journal *j;
			forget_all();
			in_journal = safe;                       /* what was only in RAM is gone */
			memcpy(written, file_safe, sizeof written);
			sealed_now();
			full = 0;
			if (!setjmp(dead)) {
				cut_after = !rnd(12) ? -1 : rnd(5) ? (long)rnd(more >= 0 ? 9000 : 3000) : (long)rnd(60);     /* some during the start itself */
				CHECK(!start_storage());
				sealed_now();
				j = mount_it();
				if (!j) { CHECK(full); refused++; longjmp(dead, 2); }
				done = which_state(safe, begun);
				if (done < begun) lost_changes += begun - done;
				check_files(done, begun);
				in_journal = done;
				begun = done;
				CHECK(!leo_persist_settled(&p));
				while (done < op_count) {
					struct op *o = ops + done;
					int late = !rnd(3), error = 0;
					begun = done + 1;
					if (o->file != ~0U && !late) error |= write_file(o->file);
					if (journal_start_transaction(j)) { CHECK(full); break; }
					for (uint32_t i = 0; i < o->metas; i++) {
						buf_t b;
						uint32_t key = o->key[i];
						CHECK(!buf_meta_bread(&device, key_at[key], (int)key_len[key], 0, &b));
						CHECK(!memcmp(b->data, state[done][key], key_len[key]));
						error |= journal_modify_block_start(j, b);
						memcpy(b->data, o->now[i], key_len[key]);
						error |= journal_modify_block_end(j, b, 0, 0);
					}
					error |= journal_end_transaction(j);
					if (o->file != ~0U && late) error |= write_file(o->file);
					done++;
					if (!rnd(4)) { error |= journal_flush(j, rnd(2)); if (!error && !full) in_journal = done; }
					if (error) CHECK(full);
					if (full && !rnd(30)) break;
					for (n = rnd(60); n--;) writer(rnd(2));
					if (!rnd(3)) all_out();
				}
				if (done == op_count && !full) {     /* an orderly end */
					journal_close(j);
					in_journal = done;
					for (n = 0; n < 2; n++) { if (!p.sealing && !leo_persist_seal(&p)) sealed_now(); while (p.sealing) writer(0); }
					CHECK(safe == op_count);
					closes++;
				}
			}
			moved += done > before ? done - before : 0;
			quiet = full ? quiet + 1 : 0;
			done = done < op_count || full ? 0 : done;
		}
		forget_all();
		/* the last look, without a cut */
		cut_after = -1; full = 0;
		in_journal = safe;
		memcpy(written, file_safe, sizeof written);
		CHECK(!start_storage());
		sealed_now();
		if (mount_it()) { done = which_state(safe, begun); check_files(done, begun); }
		else { CHECK(more < 0); refused++; }
		forget_all();
	}
	fprintf(stdout, "%u runs OK: %lu power cuts (%lu torn sectors), %lu commits, %lu journal openings, %lu changes begun again, %lu times a picture compared, %lu orderly ends, "
	    "storage full %lu times, %lu starts could not be mounted\n", runs, cuts, torn, commits, replays, lost_changes, checked, closes, fulls, refused);
	return 0;
}
