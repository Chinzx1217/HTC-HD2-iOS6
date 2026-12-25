#ifndef IOS6_LEO_PERSIST_H
#define IOS6_LEO_PERSIST_H
/* Permanent block overlay for the read-only ROOTFS.HFS (ios6/HD2DATA.BIN).
 *
 * The virtual disk is: newest page in RAM, else page in the overlay file, else
 * the base image, else (behind the end of the base) zeros. Changed 4 KiB pages
 * always go to a free slot, changed map blocks to their second copy, and a
 * superblock with the next generation is written last, so the file holds the
 * complete previous state until the new one is complete.
 *
 * A commit is the state of the disk between two requests. The file system on it
 * must therefore survive a power cut at any point: it is journaled HFS.
 *
 * Guarded pages (the files the kernel seals: SpringBoard, dyld, shared cache ...)
 * can be neither written nor taken from the overlay, whatever its age.
 *
 * Portable: the same file runs in the kernel and in persist_test.c. The caller
 * serialises every call with one mutex; leo_persist_step() gives it back through
 * io.unlock while it talks to the card. No allocation in here. */
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
#define LEO_PERSIST_PAGE 4096U
#define LEO_PERSIST_CHUNK_ENTRIES 508U
#define LEO_PERSIST_MAX_CHUNKS 4096U
#define LEO_PERSIST_MAX_GUARDS 2048U
#define LEO_PERSIST_NONE 0xffffffffU
enum leo_persist_result {
	LEO_PERSIST_OK = 0, LEO_PERSIST_IO = 1, LEO_PERSIST_RANGE = 2,
	LEO_PERSIST_BUSY = 3,       /* no room at the moment: let the writer run, then try again */
	LEO_PERSIST_FULL = 4,       /* no free slot in the overlay file */
	LEO_PERSIST_NOT_OURS = 5,   /* no valid superblock */
	LEO_PERSIST_BASE = 6,       /* made for another ROOTFS.HFS */
	LEO_PERSIST_DAMAGED = 7,    /* a map block of the committed state is damaged */
	LEO_PERSIST_UNSETTLED = 8,  /* three starts in a row did not settle */
	LEO_PERSIST_OFF = 9,        /* the PC tool asked for one start without it */
	LEO_PERSIST_IDLE = 10,
	LEO_PERSIST_GUARDED = 11,   /* page of a sealed file */
	LEO_PERSIST_PLACE = 12      /* the file is not where the PC tool put it */
};
enum { LEO_PERSIST_MODE_ON = 1, LEO_PERSIST_MODE_EMPTY = 2 };
enum { LEO_PERSIST_IMPORTED = 1U };         /* flags: HD2SAVE.BIN was taken over */

/* Every multi-byte field on the card is little endian. Places count pages of the file. */
struct leo_persist_super {
	uint8_t magic[8];
	uint32_t version, bytes;
	uint64_t generation;
	uint8_t nonce[16];
	uint32_t file_pages, base_pages, volume_pages, chunks, map_start, data_start, slots;
	uint32_t flags, base_id;
	uint32_t pristine_start, pristine_count;      /* slots 0 .. count-1 */
	uint32_t guard_start, guard_count, guard_crc;
	uint32_t place_crc;                           /* of the file's (cluster, clusters) runs */
	uint32_t reserved[239];
	uint8_t home[LEO_PERSIST_MAX_CHUNKS / 8];     /* which copy of the map block is valid */
	uint8_t present[LEO_PERSIST_MAX_CHUNKS / 8];  /* 0 = nothing in it, never written */
	uint8_t pad[LEO_PERSIST_PAGE - 1056 - 2 * (LEO_PERSIST_MAX_CHUNKS / 8) - 4];
	uint32_t crc;
};
struct leo_persist_entry { uint32_t slot, crc; };     /* slot + 1, 0 = not in the overlay */
struct leo_persist_chunk {
	uint32_t magic, index;
	uint64_t generation;
	uint32_t nonce, zero[2];
	uint32_t crc;                                     /* of the page with this field 0 */
	struct leo_persist_entry entry[LEO_PERSIST_CHUNK_ENTRIES];
};
struct leo_persist_pristine { uint32_t page, slot, crc; };
struct leo_persist_guard { uint32_t page, count; };   /* sorted, not overlapping */
struct leo_persist_control {                          /* page 2, one sector */
	uint32_t magic, nonce, attempts, request;         /* request: 1 = one start without, 2 = start empty */
	uint32_t reserved[123];
	uint32_t crc;
};

struct leo_persist_io {
	void *cookie;
	/* 0 = done. Sectors of 512 bytes. A write returns only when the card has it. */
	int (*read)(void *, uint32_t sector, uint32_t count, void *);
	int (*write)(void *, uint32_t sector, uint32_t count, const void *);
	int (*base)(void *, uint32_t sector, uint32_t count, void *);
	void (*lock)(void *);
	void (*unlock)(void *);
};
struct leo_persist_page { uint32_t page, next; uint8_t valid, state, busy, again; };
struct leo_persist_change { uint32_t page, slot, crc, old; };

struct leo_persist {
	struct leo_persist_io io;
	struct leo_persist_super super;       /* the committed one */
	struct leo_persist_super next;
	struct leo_persist_chunk chunk;       /* used by the writer only */
	uint8_t copy[LEO_PERSIST_PAGE];       /* used by the writer only */
	uint32_t *map;                        /* [volume_pages] slot + 1 */
	uint8_t *used;                        /* [(slots + 7) / 8] */
	uint8_t *arena;                       /* [page_count][4096] */
	struct leo_persist_page *pages;       /* [page_count] */
	uint32_t *hash;                       /* [hash_size], a power of two, at least 2 * page_count */
	struct leo_persist_change *changes;   /* [change_limit], at least 2 * page_count */
	struct leo_persist_guard *guards;     /* [guard_count rounded up to whole pages of the file] */
	uint32_t page_count, hash_size, change_limit, change_count, free_page, hand;
	uint32_t open_pages, sealed_pages, free_slots, slot_hand;
	uint32_t sealing, sealed_flags, flags, broken;
	uint32_t keep;                        /* set by the caller: slots only for pages that are in the overlay already; more than page_count */
	uint32_t full, reserve;               /* reserve: keep, from leo_persist_settled() on; 0 while a journal is played back */
	uint64_t commits, pages_written, writes;
};

uint32_t leo_persist_crc(uint32_t crc, const void *, uint32_t bytes);
/* Reads and checks both superblocks; the caller then knows how much memory to supply. */
int leo_persist_probe(struct leo_persist *, const struct leo_persist_io *, uint32_t file_pages, uint32_t base_pages, uint32_t base_id, uint32_t place_crc);
/* After the arrays are set. mode ON or EMPTY. Counts this start as not settled yet. */
int leo_persist_open(struct leo_persist *, int mode);
int leo_persist_settled(struct leo_persist *);

enum leo_persist_where { LEO_PERSIST_IN_RAM, LEO_PERSIST_IN_FILE, LEO_PERSIST_IN_BASE, LEO_PERSIST_IN_ZERO };
/* Where the sector is, and how many (at most `most`) follow each other there. ram / at: its place. */
enum leo_persist_where leo_persist_find(struct leo_persist *, uint32_t sector, uint32_t most, uint32_t *run, uint32_t *at, const uint8_t **ram);
int leo_persist_read(struct leo_persist *, uint32_t sector, uint32_t count, void *);
/* One sector. BUSY: nothing was changed, let leo_persist_step(p, 1) run and repeat. */
int leo_persist_write(struct leo_persist *, uint32_t sector, const void *);
/* Everything written so far becomes the next committed state. BUSY while one is under way. */
int leo_persist_seal(struct leo_persist *);
/* One piece of work: IDLE when there is none. `spill`: also write out pages not sealed yet. */
int leo_persist_step(struct leo_persist *, int spill);
#ifdef __cplusplus
}
#endif
#endif
