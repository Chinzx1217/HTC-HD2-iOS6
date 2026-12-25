#include "leo_persist.h"
#include <string.h>
#define NONE LEO_PERSIST_NONE
#define SECTORS 8U
#define GUARDS_IN_PAGE (LEO_PERSIST_PAGE / 8U)
#define PRISTINE_IN_PAGE (LEO_PERSIST_PAGE / 12U)
enum { FREE, OPEN, SEALED };
static const uint8_t SUPER_MAGIC[8] = { 'H', 'D', '2', 'P', 'E', 'R', 'S', '1' };
enum { CHUNK_MAGIC = 0x4b4e4843, CONTROL_MAGIC = 0x4c544e43, CONTROL_PAGE = 2, UNSETTLED_MAX = 3 };
typedef char super_is_a_page[sizeof(struct leo_persist_super) == LEO_PERSIST_PAGE ? 1 : -1];
typedef char chunk_is_a_page[sizeof(struct leo_persist_chunk) == LEO_PERSIST_PAGE ? 1 : -1];
typedef char control_is_a_sector[sizeof(struct leo_persist_control) == 512 ? 1 : -1];

uint32_t leo_persist_crc(uint32_t crc, const void *data, uint32_t n)
{
	static const uint32_t t[16] = { 0, 0x1db71064, 0x3b6e20c8, 0x26d930ac, 0x76dc4190, 0x6b6b51f4, 0x4db26158, 0x5005713c,
		0xedb88320, 0xf00f9344, 0xd6d6a3e8, 0xcb61b38c, 0x9b64c2b0, 0x86d3d2d4, 0xa00ae278, 0xbdbdf21c };
	const uint8_t *p = (const uint8_t *)data;
	crc = ~crc;
	while (n--) {
		crc ^= *p++;
		crc = (crc >> 4) ^ t[crc & 15U];
		crc = (crc >> 4) ^ t[crc & 15U];
	}
	return ~crc;
}
static uint32_t nonce_of(const struct leo_persist_super *s) { return leo_persist_crc(0, s->nonce, 16); }
static int bit(const uint8_t *m, uint32_t i) { return m[i >> 3] >> (i & 7U) & 1; }
static void set(uint8_t *m, uint32_t i, int on) { if (on) m[i >> 3] |= (uint8_t)(1U << (i & 7U)); else m[i >> 3] &= (uint8_t)~(1U << (i & 7U)); }

static uint32_t chunk_crc(struct leo_persist_chunk *c)
{
	uint32_t keep = c->crc, crc;
	c->crc = 0;
	crc = leo_persist_crc(0, c, LEO_PERSIST_PAGE);
	c->crc = keep;
	return crc;
}
static uint32_t home_sector(const struct leo_persist_super *s, uint32_t index, int copy) { return (s->map_start + 2U * index + (uint32_t)copy) * SECTORS; }
static uint32_t slot_sector(const struct leo_persist_super *s, uint32_t slot) { return (s->data_start + slot) * SECTORS; }

static int super_good(const struct leo_persist_super *s, uint32_t file_pages)
{
	uint32_t c, pristine, guard;
	if (memcmp(s->magic, SUPER_MAGIC, 8) || s->version != 1 || s->bytes != LEO_PERSIST_PAGE ||
	    s->crc != leo_persist_crc(0, s, LEO_PERSIST_PAGE - 4U)) return 0;
	if (!s->generation || s->file_pages != file_pages || !s->base_pages || s->volume_pages < s->base_pages ||
	    s->volume_pages > LEO_PERSIST_MAX_CHUNKS * LEO_PERSIST_CHUNK_ENTRIES || s->guard_count > LEO_PERSIST_MAX_GUARDS ||
	    s->map_start < 3 || s->map_start >= file_pages || s->pristine_start >= file_pages || s->guard_start >= file_pages ||
	    s->data_start >= file_pages || !s->slots || s->slots > file_pages - s->data_start || s->pristine_count > s->slots) return 0;
	c = (s->volume_pages + LEO_PERSIST_CHUNK_ENTRIES - 1U) / LEO_PERSIST_CHUNK_ENTRIES;
	pristine = (s->pristine_count + PRISTINE_IN_PAGE - 1U) / PRISTINE_IN_PAGE;
	guard = (s->guard_count + GUARDS_IN_PAGE - 1U) / GUARDS_IN_PAGE;
	return c == s->chunks && s->map_start + 2U * c <= s->pristine_start && s->pristine_start + pristine <= s->guard_start &&
	    s->guard_start + guard <= s->data_start;
}

int leo_persist_probe(struct leo_persist *p, const struct leo_persist_io *io, uint32_t file_pages, uint32_t base_pages, uint32_t base_id, uint32_t place_crc)
{
	int found = 0, i;
	memset(p, 0, sizeof(*p));
	p->io = *io;
	if (file_pages < 8 || file_pages > UINT32_MAX / SECTORS) return LEO_PERSIST_NOT_OURS;
	for (i = 0; i < 2; i++) {
		if (io->read(io->cookie, (uint32_t)i * SECTORS, SECTORS, &p->next)) return LEO_PERSIST_IO;
		if (!super_good(&p->next, file_pages)) continue;
		if (!found || p->next.generation > p->super.generation) p->super = p->next;
		found = 1;
	}
	if (!found) return LEO_PERSIST_NOT_OURS;
	if (p->super.place_crc != place_crc) return LEO_PERSIST_PLACE;
	return p->super.base_pages == base_pages && p->super.base_id == base_id ? LEO_PERSIST_OK : LEO_PERSIST_BASE;
}

static int write_control(struct leo_persist *p, struct leo_persist_control *c)
{
	c->magic = CONTROL_MAGIC;
	c->nonce = nonce_of(&p->super);
	c->crc = leo_persist_crc(0, c, 508);
	return p->io.write(p->io.cookie, CONTROL_PAGE * SECTORS, 1, c) ? LEO_PERSIST_IO : LEO_PERSIST_OK;
}
static int read_control(struct leo_persist *p, struct leo_persist_control *c)
{
	if (p->io.read(p->io.cookie, CONTROL_PAGE * SECTORS, 1, c)) return LEO_PERSIST_IO;
	/* damaged: counts as a start that did not settle, never as a reason not to start */
	if (c->magic != CONTROL_MAGIC || c->nonce != nonce_of(&p->super) || c->crc != leo_persist_crc(0, c, 508)) {
		memset(c, 0, sizeof(*c));
		c->attempts = 1;
	}
	return LEO_PERSIST_OK;
}

static int guarded(const struct leo_persist *p, uint32_t page)
{
	uint32_t lo = 0, hi = p->super.guard_count;
	while (lo < hi) {
		uint32_t mid = lo + (hi - lo) / 2U;
		if (page < p->guards[mid].page) hi = mid;
		else if (page - p->guards[mid].page >= p->guards[mid].count) lo = mid + 1U;
		else return 1;
	}
	return 0;
}
static int load_guards(struct leo_persist *p)
{
	const struct leo_persist_super *s = &p->super;
	uint32_t i, end = 0, pages = (s->guard_count + GUARDS_IN_PAGE - 1U) / GUARDS_IN_PAGE;
	if (pages && p->io.read(p->io.cookie, s->guard_start * SECTORS, pages * SECTORS, p->guards)) return LEO_PERSIST_IO;
	if (leo_persist_crc(0, p->guards, s->guard_count * 8U) != s->guard_crc) return LEO_PERSIST_DAMAGED;
	for (i = 0; i < s->guard_count; i++) {
		const struct leo_persist_guard *g = p->guards + i;
		if (g->page < end || !g->count || g->page >= s->volume_pages || g->count > s->volume_pages - g->page) return LEO_PERSIST_DAMAGED;
		end = g->page + g->count;
	}
	return LEO_PERSIST_OK;
}

static int take(struct leo_persist *p, uint32_t page, uint32_t slot)
{
	if (page >= p->super.volume_pages || slot >= p->super.slots || p->map[page] || bit(p->used, slot) || guarded(p, page)) return LEO_PERSIST_DAMAGED;
	p->map[page] = slot + 1U;
	set(p->used, slot, 1);
	p->free_slots--;
	return LEO_PERSIST_OK;
}

static int load_chunk(struct leo_persist *p, uint32_t index)
{
	struct leo_persist_chunk *c = &p->chunk;
	if (p->io.read(p->io.cookie, home_sector(&p->super, index, bit(p->super.home, index)), SECTORS, c)) return LEO_PERSIST_IO;
	return c->magic == CHUNK_MAGIC && c->index == index && c->nonce == nonce_of(&p->super) &&
	    c->generation <= p->super.generation && c->crc == chunk_crc(c) ? LEO_PERSIST_OK : LEO_PERSIST_DAMAGED;
}
static int store_chunk(struct leo_persist *p, uint32_t index)
{
	int copy = !bit(p->super.home, index);
	p->chunk.magic = CHUNK_MAGIC;
	p->chunk.index = index;
	p->chunk.nonce = nonce_of(&p->super);
	p->chunk.generation = p->next.generation;
	p->chunk.crc = chunk_crc(&p->chunk);
	if (p->io.write(p->io.cookie, home_sector(&p->super, index, copy), SECTORS, &p->chunk)) return LEO_PERSIST_IO;
	set(p->next.home, index, copy);
	set(p->next.present, index, 1);
	return LEO_PERSIST_OK;
}
static int store_super(struct leo_persist *p)
{
	p->next.crc = leo_persist_crc(0, &p->next, LEO_PERSIST_PAGE - 4U);
	return p->io.write(p->io.cookie, (uint32_t)(p->next.generation & 1U) * SECTORS, SECTORS, &p->next) ? LEO_PERSIST_IO : LEO_PERSIST_OK;
}

/* Back to what the PC tool made. A new state like any other: the old one stays
 * valid until this one is complete. */
static int start_empty(struct leo_persist *p)
{
	const struct leo_persist_pristine *q = (const struct leo_persist_pristine *)(const void *)&p->chunk;
	struct leo_persist_super *s = &p->super;
	uint32_t i, k;
	int r;
	p->next = *s;
	p->next.generation++;
	p->next.flags = p->flags = 0;
	memset(p->next.home, 0, sizeof(p->next.home));
	memset(p->next.present, 0, sizeof(p->next.present));
	for (i = 0; i < s->pristine_count; i++) {
		k = i % PRISTINE_IN_PAGE;
		if (!k && p->io.read(p->io.cookie, (s->pristine_start + i / PRISTINE_IN_PAGE) * SECTORS, SECTORS, &p->chunk)) return LEO_PERSIST_IO;
		if (q[k].slot != i) return LEO_PERSIST_DAMAGED;
		if (p->io.read(p->io.cookie, slot_sector(s, i), SECTORS, p->copy)) return LEO_PERSIST_IO;
		if (leo_persist_crc(0, p->copy, LEO_PERSIST_PAGE) != q[k].crc) return LEO_PERSIST_DAMAGED;
		if ((r = take(p, q[k].page, i))) return r;
	}
	for (i = 0; i < s->chunks; i++) {
		int any = 0;
		memset(&p->chunk, 0, sizeof(p->chunk));
		for (k = 0; k < LEO_PERSIST_CHUNK_ENTRIES && i * LEO_PERSIST_CHUNK_ENTRIES + k < s->volume_pages; k++) {
			uint32_t slot = p->map[i * LEO_PERSIST_CHUNK_ENTRIES + k];
			if (!slot) continue;
			if (p->io.read(p->io.cookie, slot_sector(s, slot - 1U), SECTORS, p->copy)) return LEO_PERSIST_IO;
			p->chunk.entry[k].slot = slot;
			p->chunk.entry[k].crc = leo_persist_crc(0, p->copy, LEO_PERSIST_PAGE);
			any = 1;
		}
		if (any && (r = store_chunk(p, i))) return r;
	}
	if ((r = store_super(p))) return r;
	*s = p->next;
	return LEO_PERSIST_OK;
}

int leo_persist_open(struct leo_persist *p, int mode)
{
	struct leo_persist_control *c = (struct leo_persist_control *)(void *)p->copy;
	struct leo_persist_super *s = &p->super;
	uint32_t i, k;
	int r;
	if (!p->map || !p->used || !p->arena || !p->pages || !p->hash || !p->changes || !p->guards || p->page_count < 4 ||
	    p->hash_size < 2U * p->page_count || (p->hash_size & (p->hash_size - 1U)) || p->change_limit < 2U * p->page_count) return LEO_PERSIST_RANGE;
	if ((r = read_control(p, c))) return r;
	if (c->request == 1) {
		c->request = 0;
		r = write_control(p, c);
		return r ? r : LEO_PERSIST_OFF;
	}
	if (c->request == 2) mode = LEO_PERSIST_MODE_EMPTY;
	if (mode != LEO_PERSIST_MODE_EMPTY && c->attempts >= UNSETTLED_MAX) {
		c->attempts = 0;                      /* this one start without it, the next one tries again */
		r = write_control(p, c);
		return r ? r : LEO_PERSIST_UNSETTLED;
	}
	if ((r = load_guards(p))) return r;
	memset(p->map, 0, s->volume_pages * sizeof(*p->map));
	memset(p->used, 0, (s->slots + 7U) / 8U);
	for (i = 0; i < p->hash_size; i++) p->hash[i] = NONE;
	for (i = 0; i < p->page_count; i++) {
		p->pages[i].state = FREE;
		p->pages[i].busy = p->pages[i].again = 0;
		p->pages[i].next = i + 1U < p->page_count ? i + 1U : NONE;
	}
	p->free_page = 0;
	p->free_slots = s->slots;
	p->flags = s->flags;
	p->full = p->reserve = 0;
	if (mode == LEO_PERSIST_MODE_EMPTY) {
		if ((r = start_empty(p))) return r;
	} else for (i = 0; i < s->chunks; i++) {
		if (!bit(s->present, i)) continue;
		if ((r = load_chunk(p, i))) return r;
		for (k = 0; k < LEO_PERSIST_CHUNK_ENTRIES; k++)
			if (p->chunk.entry[k].slot && (r = take(p, i * LEO_PERSIST_CHUNK_ENTRIES + k, p->chunk.entry[k].slot - 1U))) return r;
	}
	/* the pristine pages are kept for a later start with an empty overlay */
	for (i = 0; i < s->pristine_count; i++) if (!bit(p->used, i)) { set(p->used, i, 1); p->free_slots--; }
	p->slot_hand = s->pristine_count;
	if ((r = read_control(p, c))) return r;
	c->attempts = mode == LEO_PERSIST_MODE_EMPTY ? 1 : c->attempts + 1U;
	c->request = 0;
	return write_control(p, c);
}

int leo_persist_settled(struct leo_persist *p)
{
	struct leo_persist_control c;                 /* not p->copy: the writer may be using it */
	memset(&c, 0, sizeof(c));
	p->reserve = p->keep;
	return write_control(p, &c);
}

/* ---- pages in RAM: at most one open and one sealed per page ---- */
static uint32_t *bucket(struct leo_persist *p, uint32_t page) { return p->hash + (((page * 2654435761U) >> 7) & (p->hash_size - 1U)); }
static uint32_t lookup(struct leo_persist *p, uint32_t page, int state)
{
	uint32_t i = *bucket(p, page);
	while (i != NONE && (p->pages[i].page != page || p->pages[i].state != state)) i = p->pages[i].next;
	return i;
}
static void drop(struct leo_persist *p, uint32_t i)
{
	uint32_t *at = bucket(p, p->pages[i].page);
	while (*at != i) at = &p->pages[*at].next;
	*at = p->pages[i].next;
	if (p->pages[i].state == SEALED) p->sealed_pages--; else p->open_pages--;
	p->pages[i].state = FREE;
	p->pages[i].next = p->free_page;
	p->free_page = i;
}

enum leo_persist_where leo_persist_find(struct leo_persist *p, uint32_t sector, uint32_t most, uint32_t *run, uint32_t *at, const uint8_t **ram)
{
	uint32_t n = 0, first = 0;
	int kind = -1;
	*run = 0; *at = 0; *ram = 0;
	while (n < most && sector + n < p->super.volume_pages * SECTORS) {
		uint32_t s = sector + n, page = s / SECTORS, place = 0, now = SECTORS - s % SECTORS, i;
		int here = LEO_PERSIST_IN_ZERO, state;
		for (state = OPEN; state <= SEALED; state++) {
			i = lookup(p, page, state);
			if (i == NONE) continue;
			now = 1;                              /* the sectors of this page can be in different places */
			if (!(p->pages[i].valid >> (s % SECTORS) & 1U)) continue;
			if (n) goto out;
			*ram = p->arena + i * LEO_PERSIST_PAGE + s % SECTORS * 512U;
			*run = 1;
			return LEO_PERSIST_IN_RAM;
		}
		if (p->map[page]) { here = LEO_PERSIST_IN_FILE; place = slot_sector(&p->super, p->map[page] - 1U) + s % SECTORS; }
		else if (page < p->super.base_pages) { here = LEO_PERSIST_IN_BASE; place = s; }
		if (kind < 0) { kind = here; first = place; }
		else if (kind != here || (kind != LEO_PERSIST_IN_ZERO && place != first + n)) break;
		n += now;
	}
out:
	*run = n < most ? n : most;
	*at = first;
	return (enum leo_persist_where)(kind < 0 ? LEO_PERSIST_IN_ZERO : kind);
}

int leo_persist_read(struct leo_persist *p, uint32_t sector, uint32_t count, void *out)
{
	uint8_t *to = (uint8_t *)out;
	if (!count || sector >= p->super.volume_pages * SECTORS || count > p->super.volume_pages * SECTORS - sector) return LEO_PERSIST_RANGE;
	while (count) {
		uint32_t run, at;
		const uint8_t *ram;
		int bad = 0;
		switch (leo_persist_find(p, sector, count, &run, &at, &ram)) {
		case LEO_PERSIST_IN_RAM: memcpy(to, ram, 512); break;
		case LEO_PERSIST_IN_FILE: bad = p->io.read(p->io.cookie, at, run, to); break;
		case LEO_PERSIST_IN_BASE: bad = p->io.base(p->io.cookie, at, run, to); break;
		case LEO_PERSIST_IN_ZERO: memset(to, 0, run * 512U); break;
		}
		if (bad) return LEO_PERSIST_IO;
		sector += run; count -= run; to += run * 512U;
	}
	return LEO_PERSIST_OK;
}

int leo_persist_write(struct leo_persist *p, uint32_t sector, const void *bytes)
{
	uint32_t page = sector / SECTORS, i;
	if (page >= p->super.volume_pages) return LEO_PERSIST_RANGE;
	if (p->broken || p->full) return LEO_PERSIST_IO;
	if (guarded(p, page)) return LEO_PERSIST_GUARDED;
	i = lookup(p, page, OPEN);
	if (i == NONE) {
		uint32_t *at = bucket(p, page);
		/* every page in RAM has a free slot waiting for it, so a commit never runs out */
		if (p->free_slots <= p->open_pages + p->sealed_pages + (p->map[page] ? 0U : p->reserve)) {
			if (p->sealing || p->change_count || p->open_pages) return LEO_PERSIST_BUSY;
			/* A refused block must not be followed by a journal header that calls it done. */
			p->full = 1;
			return LEO_PERSIST_FULL;
		}
		i = p->free_page;
		if (i == NONE) return LEO_PERSIST_BUSY;
		p->free_page = p->pages[i].next;
		p->pages[i].page = page;
		p->pages[i].state = OPEN;
		p->pages[i].valid = p->pages[i].busy = p->pages[i].again = 0;
		p->pages[i].next = *at;
		*at = i;
		p->open_pages++;
	}
	memcpy(p->arena + i * LEO_PERSIST_PAGE + sector % SECTORS * 512U, bytes, 512);
	p->pages[i].valid |= (uint8_t)(1U << sector % SECTORS);
	if (p->pages[i].busy) p->pages[i].again = 1;
	p->writes++;
	return LEO_PERSIST_OK;
}

int leo_persist_seal(struct leo_persist *p)
{
	uint32_t i;
	if (p->broken) return LEO_PERSIST_IO;
	if (p->sealing) return LEO_PERSIST_BUSY;
	if (!p->open_pages && !p->change_count && p->flags == p->super.flags) return LEO_PERSIST_IDLE;
	for (i = 0; i < p->page_count; i++) if (p->pages[i].state == OPEN) p->pages[i].state = SEALED;
	p->sealed_pages = p->open_pages;
	p->open_pages = 0;
	p->sealed_flags = p->flags;
	p->sealing = 1;
	return LEO_PERSIST_OK;
}

/* ---- the writer ---- */
static uint32_t new_slot(struct leo_persist *p)
{
	uint32_t n, s = p->slot_hand;
	if (!p->free_slots) return NONE;
	for (n = 0; n <= p->super.slots; n++, s++) {
		if (s >= p->super.slots) s = 0;
		if (bit(p->used, s)) continue;
		set(p->used, s, 1);
		p->free_slots--;
		p->slot_hand = s + 1U;
		return s;
	}
	return NONE;
}
static void free_slot(struct leo_persist *p, uint32_t slot)
{
	if (slot < p->super.pristine_count) return;
	set(p->used, slot, 0);
	p->free_slots++;
}
static int fail(struct leo_persist *p) { p->broken = 1; return LEO_PERSIST_IO; }

static int write_page(struct leo_persist *p, uint32_t i)
{
	struct leo_persist_page *e = p->pages + i;
	struct leo_persist_change *c = 0;
	uint32_t page = e->page, slot, crc, k;
	int bad = 0;
	for (k = 0; k < p->change_count; k++) if (p->changes[k].page == page) { c = p->changes + k; break; }
	if (!c && p->change_count >= p->change_limit) return fail(p);     /* cannot happen, see step */
	slot = new_slot(p);
	if (slot == NONE) return fail(p);                                 /* cannot happen, see write */
	/* Missing sectors come from the older version. Only this thread moves pages
	 * out of RAM, so that version stays where it is meanwhile. */
	if (e->valid != 0xff) {
		uint32_t at = p->map[page];
		p->io.unlock(p->io.cookie);
		if (at) bad = p->io.read(p->io.cookie, slot_sector(&p->super, at - 1U), SECTORS, p->copy);
		else if (page < p->super.base_pages) bad = p->io.base(p->io.cookie, page * SECTORS, SECTORS, p->copy);
		else memset(p->copy, 0, LEO_PERSIST_PAGE);
		p->io.lock(p->io.cookie);
		if (bad) return fail(p);
	}
	for (k = 0; k < SECTORS; k++) if (e->valid >> k & 1U) memcpy(p->copy + k * 512U, p->arena + i * LEO_PERSIST_PAGE + k * 512U, 512);
	e->busy = 1;
	e->again = 0;
	p->io.unlock(p->io.cookie);
	crc = leo_persist_crc(0, p->copy, LEO_PERSIST_PAGE);
	bad = p->io.write(p->io.cookie, slot_sector(&p->super, slot), SECTORS, p->copy);
	p->io.lock(p->io.cookie);
	e->busy = 0;
	if (bad) return fail(p);
	p->pages_written++;
	if (e->again) { free_slot(p, slot); return LEO_PERSIST_OK; }      /* changed meanwhile: once more later */
	if (c) free_slot(p, c->slot);
	else {
		c = p->changes + p->change_count++;
		c->page = page;
		c->old = p->map[page];
	}
	c->slot = slot;
	c->crc = crc;
	p->map[page] = slot + 1U;
	drop(p, i);
	return LEO_PERSIST_OK;
}

static int commit(struct leo_persist *p)
{
	uint32_t k, n, index;
	int bad = 0;
	/* nobody else touches super, next, chunk or changes */
	p->io.unlock(p->io.cookie);
	p->next = p->super;
	p->next.generation++;
	p->next.flags = p->sealed_flags;
	for (k = 0; k < p->change_count && !bad; k++) {
		index = p->changes[k].page / LEO_PERSIST_CHUNK_ENTRIES;
		for (n = 0; n < k; n++) if (p->changes[n].page / LEO_PERSIST_CHUNK_ENTRIES == index) break;
		if (n < k) continue;                              /* done with an earlier change */
		if (bit(p->super.present, index)) bad = load_chunk(p, index);
		else memset(&p->chunk, 0, sizeof(p->chunk));
		if (bad) break;
		for (n = k; n < p->change_count; n++) if (p->changes[n].page / LEO_PERSIST_CHUNK_ENTRIES == index) {
			struct leo_persist_entry *e = p->chunk.entry + p->changes[n].page % LEO_PERSIST_CHUNK_ENTRIES;
			e->slot = p->changes[n].slot + 1U;
			e->crc = p->changes[n].crc;
		}
		bad = store_chunk(p, index);
	}
	if (!bad) bad = store_super(p);
	p->io.lock(p->io.cookie);
	if (bad) return fail(p);
	p->super = p->next;
	for (k = 0; k < p->change_count; k++) if (p->changes[k].old) free_slot(p, p->changes[k].old - 1U);
	p->change_count = 0;
	p->sealing = 0;
	p->commits++;
	return LEO_PERSIST_OK;
}

int leo_persist_step(struct leo_persist *p, int spill)
{
	uint32_t n, want;
	if (p->broken) return LEO_PERSIST_IO;
	if (p->sealing && !p->sealed_pages) return commit(p);
	if (!p->sealing) {
		if (!spill || (!p->open_pages && !p->change_count)) return LEO_PERSIST_IDLE;
		/* The table of changes keeps room for every page still in RAM. With the
		 * file nearly full, a commit gives back the slots of older versions. */
		if (!p->open_pages || p->change_count + p->page_count >= p->change_limit || p->free_slots <= p->open_pages) return leo_persist_seal(p);
	}
	want = p->sealing ? SEALED : OPEN;
	for (n = 0; n < p->page_count; n++) {
		uint32_t i = p->hand;
		p->hand = i + 1U < p->page_count ? i + 1U : 0;
		if (p->pages[i].state == want) return write_page(p, i);
	}
	return fail(p);
}
