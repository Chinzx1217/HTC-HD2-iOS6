/* See lrc.h. The rules for the lines (several times in front, words of one moment together, 20 ms) are those of the owner's iPad app.
 * Added: a translation whose times are rounded otherwise (100 ms), the order of the file inside a moment, three texts at most. */
#include "lrc.h"
#include <stdlib.h>
#include <string.h>
#include <unistd.h>

enum { TEXT_MAX = 1 << 20, LINES_MAX = 5000, SAME = 20, NEAR = 100 };

static int digit(char c) { return c >= '0' && c <= '9'; }

/* "[mm:ss]", "[mm:ss.x]", "[mm:ss.xx]", "[mm:ss.xxx]", also with : before the fraction. Returns its length or 0. */
static size_t stamp(const char *p, const char *end, char open, char close, int *ms)
{
	const char *s = p;
	int m = 0, sec = 0, frac = 0, scale = 100, n;
	if (p >= end || *p++ != open) return 0;
	for (n = 0; p < end && digit(*p) && n < 3; ++n) m = m * 10 + *p++ - '0';
	if (!n || p >= end || *p++ != ':') return 0;
	for (n = 0; p < end && digit(*p) && n < 2; ++n) sec = sec * 10 + *p++ - '0';
	if (!n) return 0;
	if (p < end && (*p == '.' || *p == ':')) {
		++p;
		for (n = 0; p < end && digit(*p) && n < 3; ++n, scale /= 10) frac += (*p++ - '0') * scale;
		if (!n) return 0;
	}
	if (p >= end || *p != close) return 0;
	*ms = (m * 60 + sec) * 1000 + frac;
	return (size_t)(p + 1 - s);
}

/* blanks at both ends, the wide one of Chinese text (E3 80 80) and the byte order mark (EF BB BF) too */
static void trim(const char **a, const char **b)
{
	for (;;) {
		size_t n = (size_t)(*b - *a);
		if (n && (unsigned char)**a <= ' ') ++*a;
		else if (n >= 3 && (!memcmp(*a, "\xe3\x80\x80", 3) || !memcmp(*a, "\xef\xbb\xbf", 3))) *a += 3;
		else if (n && (unsigned char)(*b)[-1] <= ' ') --*b;
		else if (n >= 3 && !memcmp(*b - 3, "\xe3\x80\x80", 3)) *b -= 3;
		else return;
	}
}

/* the words without the times of single words, <mm:ss.xx> */
static char *words(const char *a, const char *b)
{
	char *out = malloc((size_t)(b - a) + 1), *o = out;
	int ms;
	if (!out) return 0;
	while (a < b) {
		size_t n = stamp(a, b, '<', '>', &ms);
		if (n) a += n;
		else *o++ = *a++;
	}
	while (o > out && (unsigned char)o[-1] <= ' ') --o;
	*o = 0;
	return out;
}

static const char *line_end(const char *p, const char *end)
{
	while (p < end && *p != '\n' && *p != '\r') ++p;
	return p;
}

typedef struct { int ms, order; char *text; } raw;
static int earlier(const void *x, const void *y)
{
	const raw *a = x, *b = y;
	if (a->ms != b->ms) return a->ms < b->ms ? -1 : 1;
	return a->order - b->order;
}

static int before(const void *x, const void *y) { return ((const raw *)x)->order - ((const raw *)y)->order; }

/* The end of the moment that begins at `i`. Up to SAME: always one. Up to NEAR: too, but not where lines follow each other that
 * quickly (the next or the last one is as near), and not two moments that have a translation each. */
static int moment(const raw *all, int count, int i)
{
	int same = i, near, k;
	while (same < count && all[same].ms - all[i].ms <= SAME) ++same;
	for (near = same; near < count && all[near].ms - all[i].ms <= NEAR; ++near) ;
	if (near == same || (near < count && all[near].ms - all[near - 1].ms <= NEAR) || (i && all[i].ms - all[i - 1].ms <= NEAR)) return same;
	for (k = same + 1; same - i > 1 && k < near; ++k) if (all[k].ms - all[k - 1].ms <= SAME) return same;
	return near;
}

int hd2_lyr_parse(const char *p, size_t n, hd2_lyr_line **out)
{
	const char *end;
	raw *all = 0;
	int count = 0, room = 0, offset = 0, made = 0;
	*out = 0;
	if (!p) return 0;
	if (n > TEXT_MAX) n = TEXT_MAX;
	for (end = p + n; p < end; ) {
		const char *stop = line_end(p, end), *a = p, *b = stop, *q, *last = 0;
		int ms;
		p = stop < end ? stop + 1 : end;
		trim(&a, &b);
		for (q = a; q < b; ) {                                  /* the words are what stands behind the last time */
			size_t k = stamp(q, b, '[', ']', &ms);
			if (k) last = q += k;
			else ++q;
		}
		if (!last) {
			if (b - a > 9 && !strncmp(a, "[offset:", 8)) {
				int sign = 1, v = 0;
				for (q = a + 8; q < b && *q == ' '; ++q) ;
				if (q < b && (*q == '+' || *q == '-')) sign = *q++ == '-' ? -1 : 1;
				for (; q < b && digit(*q) && v < 100000; ++q) v = v * 10 + *q - '0';
				if (q < b && *q == ']') offset = sign * v;
			}
			continue;
		}
		q = last;
		trim(&q, &b);
		if (q == b) continue;
		for (const char *t = a; t < last; ) {
			size_t k = stamp(t, last, '[', ']', &ms);
			if (!k) { ++t; continue; }
			t += k;
			if (count == LINES_MAX) break;
			if (count == room) {
				raw *more = realloc(all, sizeof(raw) * (size_t)(room = room ? room * 2 : 128));
				if (!more) goto done;
				all = more;
			}
			all[count].text = words(q, b);
			if (!all[count].text) goto done;
			if (!all[count].text[0]) { free(all[count].text); continue; }
			all[count].ms = ms;
			all[count].order = count;
			++count;
		}
	}
done:
	if (!count) { free(all); return 0; }
	qsort(all, (size_t)count, sizeof(raw), earlier);
	hd2_lyr_line *lines = calloc((size_t)count, sizeof *lines);
	for (int i = 0, end; i < count; i = end) {
		size_t size = 0;
		int ms = all[i].ms, k, n = 0;
		const char *kept[HD2_LYR_TOGETHER];
		end = moment(all, count, i);
		qsort(all + i, (size_t)(end - i), sizeof(raw), before);         /* the original stands first in the file */
		for (k = i; k < end && n < HD2_LYR_TOGETHER; ++k) {
			int twice = 0;
			for (int o = 0; o < n; ++o) twice |= !strcmp(kept[o], all[k].text);
			if (twice) continue;
			kept[n++] = all[k].text;
			size += strlen(all[k].text) + 1;
		}
		char *both = lines ? malloc(size) : 0, *o = both;
		for (k = 0; both && k < n; ++k) {
			size_t x = strlen(kept[k]);
			memcpy(o, kept[k], x);
			o[x] = k + 1 < n ? '\n' : 0;
			o += x + 1;
		}
		if (both) {
			lines[made].ms = ms;
			lines[made++].text = both;
		}
		for (k = i; k < end; ++k) free(all[k].text);
	}
	free(all);
	for (int i = 0; i < made; ++i) {                                /* a positive offset shows the words earlier */
		lines[i].ms -= offset;
		if (lines[i].ms < 0) lines[i].ms = 0;
	}
	*out = lines;
	return made;
}

void hd2_lyr_free(hd2_lyr_line *lines, int count)
{
	for (int i = 0; i < count; ++i) free(lines[i].text);
	free(lines);
}

int hd2_lyr_at(const hd2_lyr_line *lines, int count, int now)
{
	int a = 0, b = count;
	while (a < b) {
		int m = (a + b) / 2;
		if (lines[m].ms <= now) a = m + 1;
		else b = m;
	}
	return a - 1;
}

char *hd2_lyr_plain(const char *p, size_t n)
{
	if (n > TEXT_MAX) n = TEXT_MAX;
	const char *end = p + n;
	char *out = malloc(n + 2), *o = out;
	int blank = 0;
	if (!out) return 0;
	while (p < end) {
		const char *stop = line_end(p, end), *a = p, *b = stop, *c;
		p = stop == end ? end : stop + (stop + 1 < end && stop[0] == '\r' && stop[1] == '\n' ? 2 : 1);
		trim(&a, &b);
		if (b - a > 3 && *a == '[' && b[-1] == ']') {           /* [ar:Name] and the like; "[Chorus]" stays */
			for (c = a + 1; c < b && ((*c | 32) >= 'a' && (*c | 32) <= 'z'); ++c) ;
			if (*c == ':') continue;
		}
		if (a == b) { blank = o != out; continue; }
		if (blank) *o++ = '\n';
		blank = 0;
		memcpy(o, a, (size_t)(b - a));
		o += b - a;
		*o++ = '\n';
	}
	if (o > out) --o;
	*o = 0;
	return out;
}

static int utf8_ok(const unsigned char *p, size_t n)
{
	for (size_t i = 0; i < n; ) {
		int k = p[i] < 0x80 ? 0 : p[i] >= 0xc2 && p[i] < 0xe0 ? 1 : (p[i] & 0xf0) == 0xe0 ? 2 : p[i] >= 0xf0 && p[i] < 0xf5 ? 3 : -1;
		if (k < 0) return 0;
		for (++i; k; --k, ++i) {
			if (i == n) return 1;                           /* cut in the middle of a letter */
			if ((p[i] & 0xc0) != 0x80) return 0;
		}
	}
	return 1;
}

int hd2_lyr_guess(const unsigned char *p, size_t n, size_t *skip)
{
	size_t zero[2] = { 0, 0 }, i;
	*skip = 0;
	if (n >= 3 && !memcmp(p, "\xef\xbb\xbf", 3)) { *skip = 3; return HD2_LYR_UTF8; }
	if (n >= 2 && p[0] == 0xff && p[1] == 0xfe) { *skip = 2; return HD2_LYR_UTF16LE; }
	if (n >= 2 && p[0] == 0xfe && p[1] == 0xff) { *skip = 2; return HD2_LYR_UTF16BE; }
	for (i = 0; i < n && i < 4096; ++i) if (!p[i]) ++zero[i & 1];
	if (zero[1] > 4 && zero[1] > zero[0]) return HD2_LYR_UTF16LE;   /* the digits and brackets of the times have a zero byte */
	if (zero[0] > 4) return HD2_LYR_UTF16BE;
	if (utf8_ok(p, n)) return HD2_LYR_UTF8;

	/* Two bytes a letter. Shift JIS: half of a Japanese text is kana, 82 9F..F1 and 83 40..96. Big5: its frequent letters start with
	 * A4..C6 and about 4 of 10 have a second byte below 7F, which hardly happens in GB. */
	size_t kana = 0, jis = 0, low = 0, pairs = 0;
	int big5 = 1, japan = 1;
	for (i = 0; i < n; ++i) {
		unsigned c = p[i], d = i + 1 < n ? p[i + 1] : 0;
		if (c < 0x80) continue;
		if (c >= 0xa1 && c <= 0xdf) continue;                   /* half wide kana, one byte */
		if (c == 0x80 || c == 0xa0 || c > 0xfc || (d && (d < 0x40 || d == 0x7f || d > 0xfc))) { japan = 0; break; }
		++jis;
		if ((c == 0x82 && d >= 0x9f && d <= 0xf1) || (c == 0x83 && d >= 0x40 && d <= 0x96)) ++kana;
		++i;
	}
	if (japan && kana * 4 >= jis && kana) return HD2_LYR_SJIS;
	for (i = 0; i < n; ++i) {
		unsigned c = p[i], d = i + 1 < n ? p[i + 1] : 0;
		if (c < 0x80) continue;
		if (d && (c < 0xa1 || c > 0xf9 || d < 0x40 || (d > 0x7e && d < 0xa1) || d == 0xff)) { big5 = 0; break; }
		++pairs;
		if (c >= 0xa4 && c <= 0xc6 && d < 0x7f) ++low;
		++i;
	}
	return big5 && low * 6 >= pairs ? HD2_LYR_BIG5 : HD2_LYR_GB18030;
}

/* ---- the tag of a song file ---- */

static int get(int fd, long long at, void *to, size_t n)
{
	return pread(fd, to, n, (off_t)at) == (ssize_t)n;
}

static unsigned be(const unsigned char *p, int n)
{
	unsigned v = 0;
	while (n--) v = v << 8 | *p++;
	return v;
}

static unsigned seven(const unsigned char *p) { return (p[0] & 127u) << 21 | (p[1] & 127u) << 14 | (p[2] & 127u) << 7 | (p[3] & 127u); }

static size_t joined(unsigned char *p, size_t n)                        /* FF 00 -> FF, the "unsynchronisation" of ID3 */
{
	size_t o = 0;
	for (size_t i = 0; i < n; ++i) {
		p[o++] = p[i];
		if (p[i] == 0xff && i + 1 < n && !p[i + 1]) ++i;
	}
	return o;
}

static int begins(int fd, long long at, long long end)                  /* a frame name, the padding or the end */
{
	unsigned char a;
	return at == end || (at < end && get(fd, at, &a, 1) && (!a || (a >= 'A' && a <= 'Z')));
}

static unsigned char *mp3(int fd, size_t *n, int *kind)
{
	unsigned char h[10];
	if (!get(fd, 0, h, 10) || memcmp(h, "ID3", 3) || h[3] < 2 || h[3] > 4) return 0;
	int version = h[3], head = version == 2 ? 6 : 10, whole = version < 4 && h[5] & 0x80;
	long long at = 10, end = 10 + (long long)seven(h + 6);
	if (version > 2 && h[5] & 0x40) {                               /* extended header */
		if (!get(fd, at, h, 4)) return 0;
		at += version == 4 ? seven(h) : be(h, 4) + 4ll;
	}
	for (int frames = 0; at + head <= end && frames < 500; ++frames) {
		if (!get(fd, at, h, (size_t)head) || !h[0]) return 0;
		size_t size = version == 2 ? be(h + 3, 3) : version == 4 ? seven(h + 4) : be(h + 4, 4);
		int packed = version == 4 ? h[9] & 0x0c : version == 3 ? h[9] & 0xc0 : 0;       /* packed or locked: not for us */
		int loose = whole || (version == 4 && h[9] & 2);
		size_t extra = (version == 4 && h[9] & 1 ? 4 : 0) + ((version == 4 ? h[9] & 0x40 : version == 3 ? h[9] & 0x20 : 0) ? 1 : 0);
		long long body = at + head;
		if (version == 4 && be(h + 4, 4) > 127) {               /* some programs write the size of 2.4 like that of 2.3 */
			size_t plain = be(h + 4, 4);
			if (((h[4] | h[5] | h[6] | h[7]) & 128) || (!begins(fd, body + (long long)size, end) && begins(fd, body + (long long)plain, end))) size = plain;
		}
		if (body + (long long)size > end) return 0;
		at = body + (long long)size;
		if (memcmp(h, version == 2 ? "ULT" : "USLT", version == 2 ? 3 : 4) || packed || size < 6 + extra || size > TEXT_MAX) continue;
		size -= extra;
		unsigned char *p = malloc(size + 2);
		if (!p) return 0;
		if (!get(fd, body + (long long)extra, p, size)) { free(p); return 0; }
		if (loose) size = joined(p, size);
		/* coding, language of three letters, a description that ends with zero, the words */
		int code = p[0];
		size_t i = 4;
		if (code == 1 || code == 2) {
			while (i + 1 < size && (p[i] || p[i + 1])) i += 2;
			i += 2;
		} else {
			while (i < size && p[i]) ++i;
			++i;
		}
		if (i >= size || code > 3) { free(p); continue; }
		size -= i;
		memmove(p, p + i, size);
		if (code == 1 || code == 2) {
			while (size >= 2 && !p[size - 1] && !p[size - 2]) size -= 2;
			*kind = code == 2 ? HD2_LYR_UTF16BE : -1;
			if (code == 1 && !(size >= 2 && ((p[0] == 0xff && p[1] == 0xfe) || (p[0] == 0xfe && p[1] == 0xff)))) *kind = HD2_LYR_UTF16LE;
		} else {
			while (size && !p[size - 1]) --size;
			*kind = -1;                                     /* "Latin" is often GBK or Big5 in truth */
		}
		if (!size) { free(p); continue; }
		*n = size;
		return p;
	}
	return 0;
}

static unsigned char *m4a(int fd, size_t *n, int *kind)
{
	static const char *const path[] = { "moov", "udta", "meta", "ilst", "\xa9lyr", "data" };
	long long at = 0, end = lseek(fd, 0, SEEK_END);
	int level = 0;
	for (int boxes = 0; at + 8 <= end && boxes < 2000; ++boxes) {
		unsigned char h[16];
		if (!get(fd, at, h, 8)) return 0;
		long long size = be(h, 4), head = 8;
		if (size == 1) {
			if (!get(fd, at + 8, h + 8, 8)) return 0;
			size = (long long)(be(h + 8, 4) & 0x7fffffff) << 32 | be(h + 12, 4);
			head = 16;
		} else if (!size) size = end - at;
		if (size < head || size > end - at) return 0;
		if (memcmp(h + 4, path[level], 4)) { at += size; continue; }
		end = at + size;
		at += head;
		if (level == 2) {                                       /* "meta" has four bytes more, not in every file */
			if (!get(fd, at, h, 8)) return 0;
			if (memcmp(h + 4, "hdlr", 4)) at += 4;
		}
		if (++level < 6) continue;
		at += 8;                                                /* kind and place */
		if (at >= end || end - at > TEXT_MAX) return 0;
		*n = (size_t)(end - at);
		unsigned char *p = malloc(*n);
		if (!p) return 0;
		if (!get(fd, at, p, *n)) { free(p); return 0; }
		*kind = -1;
		return p;
	}
	return 0;
}

unsigned char *hd2_lyr_tag(int fd, size_t *n, int *kind)
{
	unsigned char h[8];
	if (!get(fd, 0, h, 8)) return 0;
	return !memcmp(h + 4, "ftyp", 4) ? m4a(fd, n, kind) : mp3(fd, n, kind);
}
