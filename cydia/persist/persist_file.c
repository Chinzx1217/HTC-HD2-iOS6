/* persist_file ROOTFS.HFS HD2DATA.BIN BASE_ID(hex) [write]   the kernel's code on a file made by persist.py.
 * Prints the CRC of the whole volume as the phone would read it; with `write` it first writes 3000 sectors in three commits. */
#include "leo_persist.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
static FILE *base, *data;
static int get(FILE *f, uint32_t s, uint32_t n, void *b) { return fseeko64(f, (long long)s * 512, SEEK_SET) || fread(b, 512, n, f) != n; }
static int c_read(void *x, uint32_t s, uint32_t n, void *b) { (void)x; return get(data, s, n, b); }
static int b_read(void *x, uint32_t s, uint32_t n, void *b) { (void)x; return get(base, s, n, b); }
static int c_write(void *x, uint32_t s, uint32_t n, const void *b) { (void)x; return fseeko64(data, (long long)s * 512, SEEK_SET) || fwrite(b, 512, n, data) != n || fflush(data); }
static void nothing(void *x) { (void)x; }
static long long size(FILE *f) { fseeko64(f, 0, SEEK_END); return ftello64(f); }
int main(int argc, char **argv)
{
	static struct leo_persist p;
	const struct leo_persist_io io = { 0, c_read, c_write, b_read, nothing, nothing };
	static uint8_t buf[256 * 512];
	uint32_t s, n, crc = 0, k;
	int r;
	if (argc < 4 || !(base = fopen(argv[1], "rb")) || !(data = fopen(argv[2], "r+b"))) return 2;
	r = leo_persist_probe(&p, &io, (uint32_t)(size(data) / 4096), (uint32_t)(size(base) / 4096), (uint32_t)strtoul(argv[3], 0, 16), 0);
	if (r) { printf("probe %d\n", r); return 1; }
	p.page_count = 512; p.hash_size = 1024; p.change_limit = 1536;
	p.map = malloc(p.super.volume_pages * 4UL); p.used = malloc(p.super.slots / 8 + 1); p.arena = malloc(512 * 4096); p.pages = malloc(512 * sizeof(*p.pages));
	p.hash = malloc(4096); p.changes = malloc(1536 * sizeof(*p.changes)); p.guards = malloc(((p.super.guard_count + 511) & ~511U) * 8UL);
	r = leo_persist_open(&p, LEO_PERSIST_MODE_ON);
	if (r) { printf("open %d\n", r); return 1; }
	if (argc > 4) for (k = 0; k < 3000; k++) {
		uint32_t at = (uint32_t)(((uint64_t)k * 7919 * 131) % (p.super.volume_pages * 8ULL));
		if (at < 64) continue;                         /* not the volume header */
		memset(buf, (int)(k & 255), 512);
		while ((r = leo_persist_write(&p, at, buf)) == LEO_PERSIST_BUSY) if (leo_persist_step(&p, 1)) return 3;
		if (r && r != LEO_PERSIST_GUARDED) return 4;
		if (k % 1000 == 999) { while ((r = leo_persist_step(&p, 1)) == LEO_PERSIST_OK) ; if (r != LEO_PERSIST_IDLE) return 5; }
	}
	if (leo_persist_settled(&p)) return 6;
	for (s = 0; s < p.super.volume_pages * 8U; s += n) {
		n = p.super.volume_pages * 8U - s; if (n > 256) n = 256;
		if (leo_persist_read(&p, s, n, buf)) return 7;
		crc = leo_persist_crc(crc, buf, n * 512);
	}
	printf("%08x generation %llu\n", crc, (unsigned long long)p.super.generation);
	return 0;
}
