/* The web server of Wi-Fi Share, see share.h. Nothing is logged. */
#include "share.h"
#include <arpa/inet.h>
#include <ctype.h>
#include <dirent.h>
#include <errno.h>
#include <fcntl.h>
#include <netinet/in.h>
#include <pthread.h>
#include <signal.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <strings.h>
#include <sys/select.h>
#include <sys/socket.h>
#include <sys/stat.h>
#include <sys/time.h>
#include <time.h>
#include <unistd.h>
#ifdef __APPLE__
#include <mach/mach_time.h>
#endif

#ifndef WS_HOLD
#define WS_HOLD 120                     // seconds a broken upload waits to be continued
#endif
enum { CONNS = 10, HEAD = 4096, BLOCK = 128 << 10, LISTED = 60, NAME = 120, TOKEN = 32 };
enum { PHOTO, SONG };
enum { FREE, READ_HEAD, READ_BODY, UPLOAD, WAIT, SEND, DRAIN };
enum { ROOM = 256 << 10, THUMB_MAX = 24 << 20 };        // ROOM: the library's own small pictures and entries

typedef struct {
    int state, fd, file, slot;          // slot: of the device that is signed in
    time_t since;                       // last sign of life
    size_t in, head_end;
    char head[HEAD + 1];
    char *body; size_t body_n, body_got;        // small bodies only
    char *out; size_t out_n, out_at;
    char *tail; size_t tail_n;          // sent after out, not copied
    int64_t left;                       // of the file being sent
    int bare;                           // HEAD request
    uint32_t ticket;
    int asked;
} conn;

typedef struct { char token[TOKEN + 1]; time_t seen; } device;

static struct {
    pthread_mutex_t lock;
    pthread_t thread;
    int running, listener, wake[2];
    volatile int end;
    ws_host h;
    char host[40], code[7];
    int wrong; time_t next_try;
    device who[WS_CLIENTS];
    ws_state st;
    conn c[CONNS];
    uint32_t tickets;
    /* the one upload */
    int up_state;                       // 0 none, 1 promised, 2 arriving, 3 the library has the file, 4 broken off, may be continued
    int up_kind, up_slot, up_fd, up_conn, up_fill;
    uint32_t up_id, up_ticket;
    time_t up_since;
    int64_t up_size, up_got, up_at;
    uint32_t last_id; int last_slot; char last_why[16];     // how the upload before ended (empty = well), for a browser that did not hear it
    char up_name[NAME + 8];
    unsigned char *block;
    int64_t spool_high;                 // how much of the spool file is there already
    struct answer { struct answer *next; uint32_t ticket; int status; const char *type; void *data; size_t n; } *answers;
} S = { .lock = PTHREAD_MUTEX_INITIALIZER, .listener = -1, .wake = {-1, -1}, .up_fd = -1 };

/* seconds of a clock that nobody sets: iOS sets the other one when Wi-Fi comes, and that must not look like a long silence */
static time_t now(void) {
#ifdef __APPLE__
    static mach_timebase_info_data_t b;
    if (!b.denom) mach_timebase_info(&b);
    return (time_t)((double)mach_absolute_time() * b.numer / b.denom / 1e9) + 100000;    // never near 0, that means "never"
#else
    return time(NULL);
#endif
}
static int past(time_t since, int seconds) { time_t t = now(); return t < since || t - since > seconds; }

// ---- names and contents ----
static int utf8(const unsigned char *s) {              // length of a valid character at s, 0 = invalid
    if (*s < 0x80) return 1;
    int n = *s >= 0xc2 && *s < 0xe0 ? 2 : (*s & 0xf0) == 0xe0 ? 3 : *s >= 0xf0 && *s < 0xf5 ? 4 : 0;
    for (int i = 1; i < n; i++) if ((s[i] & 0xc0) != 0x80) return 0;
    if ((*s == 0xe0 && s[1] < 0xa0) || (*s == 0xed && s[1] > 0x9f) || (*s == 0xf0 && s[1] < 0x90) || (*s == 0xf4 && s[1] > 0x8f)) return 0;
    return n;
}
int ws_clean_name(const char *in, char *out, size_t size) {
    const char *p = in, *q;
    for (q = in; *q; q++) if (*q == '/' || *q == '\\') p = q + 1;
    const char *dot = strrchr(p, '.');
    size_t ext = dot && strlen(dot) <= 6 ? strlen(dot) : 0, n = 0;     // the ending survives when the name is cut
    for (int k; *p; p += k) {
        k = utf8((const unsigned char *)p);
        if (!k) { k = 1; continue; }
        unsigned char c = (unsigned char)*p;
        if ((!n && (c == '.' || c == ' ')) || c < 0x20 || c == 0x7f || (c == 0xc2 && (unsigned char)p[1] < 0xa0)) continue;              // control characters
        if (c == 0xe2 && (unsigned char)p[1] == 0x80 && ((unsigned char)p[2] >= 0xa8 && (unsigned char)p[2] <= 0xae)) continue; // line ends, writing direction
        if (k == 4 || strchr(":*?\"<>|", c)) { if (n + ext + 2 > size) { if (p < dot) p = dot - k; continue; } out[n++] = '-'; continue; }
        if (dot && p < dot && n + k + ext + 1 > size) { p = dot - k; continue; }
        if (n + k + 1 > size) break;
        memcpy(out + n, p, k);
        n += k;
    }
    while (n && out[n - 1] == ' ') n--;
    out[n] = 0;
    return n != 0;
}
static const char *ending(const char *name) { const char *d = strrchr(name, '.'); return d && d != name ? d + 1 : ""; }

int ws_song_kind(const char *name, const unsigned char h[12]) {
    const char *e = ending(name);
    int mpeg = h[0] == 0xff && (h[1] & 0xe0) == 0xe0, id3 = !memcmp(h, "ID3", 3), form = !memcmp(h, "FORM", 4);
    if (!strcasecmp(e, "mp3")) return id3 || (mpeg && (h[1] & 6));
    if (!strcasecmp(e, "aac")) return (mpeg && !(h[1] & 6)) || id3;
    if (!strcasecmp(e, "m4a")) return !memcmp(h + 4, "ftyp", 4);
    if (!strcasecmp(e, "wav")) return !memcmp(h, "RIFF", 4) && !memcmp(h + 8, "WAVE", 4);
    if (!strcasecmp(e, "caf")) return !memcmp(h, "caff", 4);
    if (!strcasecmp(e, "aif") || !strcasecmp(e, "aiff")) return form && !memcmp(h + 8, "AIF", 3);
    return !strcasecmp(e, "lrc");                       // words of the song with the same name
}
const char *ws_picture_kind(const unsigned char h[12]) {
    if (h[0] == 0xff && h[1] == 0xd8 && h[2] == 0xff) return "image/jpeg";
    if (!memcmp(h, "\x89PNG\r\n\x1a\n", 8)) return "image/png";
    if (!memcmp(h, "GIF87a", 6) || !memcmp(h, "GIF89a", 6)) return "image/gif";
    return NULL;
}
/* A PNG or GIF is unpacked as a whole, 4 bytes a pixel; a JPEG in parts, but not a progressive one. */
int ws_picture_fits(int fd, int64_t size) {
    unsigned char b[24];
    if (pread(fd, b, 24, 0) != 24) return 0;
    const char *kind = ws_picture_kind(b);
    if (!kind) return 0;
    int64_t w = 0, h = 0, most = 3 << 20;
    if (kind[6] == 'p') {
        if (memcmp(b + 12, "IHDR", 4)) return 0;
        w = (int64_t)b[16] << 24 | b[17] << 16 | b[18] << 8 | b[19];
        h = (int64_t)b[20] << 24 | b[21] << 16 | b[22] << 8 | b[23];
    } else if (kind[6] == 'g') {
        w = b[6] | b[7] << 8;
        h = b[8] | b[9] << 8;
    } else for (int64_t at = 2; ;) {
        if (at + 9 > size || pread(fd, b, 9, at) != 9 || b[0] != 0xff) return 0;
        if (b[1] == 0xff) { at++; continue; }           // filling
        if (b[1] == 0x01 || (b[1] >= 0xd0 && b[1] <= 0xd8)) { at += 2; continue; }
        if (b[1] == 0xd9 || b[1] == 0xda) return 0;     // picture data before the size
        if (b[1] >= 0xc0 && b[1] <= 0xcf && b[1] != 0xc4 && b[1] != 0xc8 && b[1] != 0xcc) {
            h = b[5] << 8 | b[6];
            w = b[7] << 8 | b[8];
            most = b[1] == 0xc0 || b[1] == 0xc1 ? 25000000 : 5 << 20;
            break;
        }
        int n = b[2] << 8 | b[3];
        if (n < 2) return 0;
        at += 2 + n;
    }
    if (w <= 0 || h <= 0) return 0;
    return w > 20000 || h > 20000 || w * h > most ? -1 : 1;
}
/* "100APPLE/IMG_0001.JPG" and nothing else */
static int photo_id(const char *id) {
    if (strlen(id) < 14 || strlen(id) > 40 || id[8] != '/') return 0;
    for (int i = 0; i < 8; i++) if (i < 3 ? !isdigit((unsigned char)id[i]) : !isalnum((unsigned char)id[i])) return 0;
    const char *d = strchr(id, '.');
    if (!d || d == id + 9) return 0;
    for (const char *p = id + 9; p < d; p++) if (!isalnum((unsigned char)*p) && *p != '_' && *p != '-') return 0;
    return !strcasecmp(d, ".jpg") || !strcasecmp(d, ".jpeg") || !strcasecmp(d, ".png") || !strcasecmp(d, ".gif") || !strcasecmp(d, ".tif") || !strcasecmp(d, ".tiff");
}
static int regular(const char *path, int64_t *size) {
    struct stat s;
    if (lstat(path, &s) || !S_ISREG(s.st_mode)) return 0;
    if (size) *size = s.st_size;
    return 1;
}

// ---- answers ----
static void trouble(const char *what) { snprintf(S.st.trouble, sizeof(S.st.trouble), "%s", what); }

static void upload_end(void) {                          // whatever was arriving is gone
    if (S.up_fd >= 0) close(S.up_fd);
    S.up_fd = -1;
    if ((S.up_state == 2 || S.up_state == 4) && S.up_kind == SONG) {
        char part[600];
        snprintf(part, sizeof(part), "%s/.hd2share.part", S.h.music);
        unlink(part);
    }
    S.up_state = 0;
    S.st.name[0] = 0;
    S.st.done = S.st.total = 0;
}
static int block_out(void);
static void upload_last(const char *why) {              // before upload_end
    S.last_id = S.up_id;
    S.last_slot = S.up_slot;
    snprintf(S.last_why, sizeof(S.last_why), "%s", why);
}
static void drop(conn *c) {
    if (S.up_state == 2 && S.up_conn == (int)(c - S.c)) {       // what has arrived stays for a while
        if (S.up_got < 12) S.up_got = S.up_at = S.up_fill = 0;  // the kind of file is not proven yet: from the beginning
        if (block_out()) { S.up_state = 4; S.up_since = now(); S.st.done = S.up_got; }
        else { trouble("space"); upload_last("space"); upload_end(); }
    }
    if (c->fd >= 0) close(c->fd);
    if (c->file >= 0) close(c->file);
    free(c->body);
    free(c->out);
    free(c->tail);
    memset(c, 0, sizeof(*c));
    c->fd = c->file = -1;
}
static const char *phrase(int s) {
    switch (s) {
        case 200: return "OK"; case 400: return "Bad Request"; case 401: return "Unauthorized"; case 403: return "Forbidden";
        case 404: return "Not Found"; case 405: return "Method Not Allowed"; case 409: return "Conflict"; case 411: return "Length Required";
        case 413: return "Payload Too Large"; case 415: return "Unsupported Media Type"; case 423: return "Locked"; case 429: return "Too Many Requests";
        case 431: return "Request Header Fields Too Large"; case 504: return "Gateway Timeout"; case 507: return "Insufficient Storage"; default: return "Error";
    }
}
/* data: copied, or NULL when a file follows with n bytes */
static void reply(conn *c, int status, const char *type, const void *data, int64_t n) {
    char *o = malloc(900 + (data ? (size_t)n : 0));
    if (!o) { drop(c); return; }
    int k = snprintf(o, 900, "HTTP/1.1 %d %s\r\nContent-Type: %s\r\nContent-Length: %lld\r\nConnection: close\r\nCache-Control: no-store\r\n"
        "X-Content-Type-Options: nosniff\r\nX-Frame-Options: DENY\r\nReferrer-Policy: no-referrer\r\nCross-Origin-Resource-Policy: same-origin\r\n"
        "Content-Security-Policy: default-src 'none'; style-src 'unsafe-inline'; script-src 'unsafe-inline'; img-src blob: data:; connect-src 'self'; "
        "base-uri 'none'; form-action 'none'; frame-ancestors 'none'\r\n\r\n", status, phrase(status), type, (long long)n);
    if (data && !c->bare) { memcpy(o + k, data, (size_t)n); k += (int)n; }
    free(c->out);
    c->out = o;
    c->out_n = (size_t)k;
    c->out_at = 0;
    c->left = data || c->bare ? 0 : n;
    c->state = SEND;
    c->since = now();
}
static void json(conn *c, int status, const char *text) { reply(c, status, "application/json; charset=utf-8", text, (int64_t)strlen(text)); }
static void no(conn *c, int status, const char *why) {
    char t[64];
    snprintf(t, sizeof(t), "{\"error\":\"%s\"}", why);
    json(c, status, t);
}
static void send_file(conn *c, const char *path, const char *type) {
    int64_t n;
    int f = regular(path, &n) ? open(path, O_RDONLY | O_NOFOLLOW) : -1;
    if (f < 0) { no(c, 404, "gone"); return; }
    reply(c, 200, type, NULL, n);
    if (c->state != SEND) { close(f); return; }
    c->file = f;
}
static void ask(conn *c, int what, const char *text, size_t n) {
    c->ticket = ++S.tickets ? S.tickets : ++S.tickets;
    c->state = WAIT;
    c->asked = what;
    c->since = now();
    S.h.ask(what, c->ticket, text, n);
}

// ---- the request ----
static int same(const char *a, const char *b) {         // always looks at all of it
    size_t n = strlen(a);
    unsigned char d = n != strlen(b);
    for (size_t i = 0; i < n && b[i]; i++) d |= (unsigned char)(a[i] ^ b[i]);
    return !d && n;
}
static int header(conn *c, const char *name, char *out, size_t size) {  // number of times it is there; out = the last one
    int found = 0;
    size_t k = strlen(name);
    out[0] = 0;
    for (char *p = strstr(c->head, "\r\n"); p && p + 2 < c->head + c->head_end - 2; p = strstr(p + 2, "\r\n")) {
        char *l = p + 2;
        if (strncasecmp(l, name, k) || l[k] != ':') continue;
        l += k + 1;
        while (*l == ' ' || *l == '\t') l++;
        size_t n = strcspn(l, "\r\n");
        while (n && (l[n - 1] == ' ' || l[n - 1] == '\t')) n--;
        if (n >= size) return -1;
        memcpy(out, l, n);
        out[n] = 0;
        found++;
    }
    return found;
}
static int hex(int c) { return c >= '0' && c <= '9' ? c - '0' : (c | 32) >= 'a' && (c | 32) <= 'f' ? (c | 32) - 'a' + 10 : -1; }
static int query(const char *q, const char *name, char *out, size_t size) {     // a decoded value; 0 = not there or not usable
    size_t k = strlen(name), n = 0;
    out[0] = 0;
    for (; q && *q; q = strchr(q, '&') ? strchr(q, '&') + 1 : NULL) {
        if (strncmp(q, name, k) || q[k] != '=') continue;
        for (q += k + 1; *q && *q != '&'; q++) {
            int c = (unsigned char)*q;
            if (c == '%') {
                int a = hex((unsigned char)q[1]), b = a < 0 ? -1 : hex((unsigned char)q[2]);
                if (b < 0 || !(c = a << 4 | b)) return 0;
                q += 2;
            } else if (c == '+') c = ' ';
            if (n + 1 >= size) return 0;
            out[n++] = (char)c;
        }
        out[n] = 0;
        return 1;
    }
    return 0;
}
static int number(const char *t, int64_t *out) {
    size_t n = strlen(t);
    if (!n || n > 12 || strspn(t, "0123456789") != n) return 0;
    *out = strtoll(t, NULL, 10);
    return 1;
}

static void login(conn *c) {
    char t[128];
    if (S.st.locked) { no(c, 423, "locked"); return; }
    time_t w = S.next_try - now();
    if (w > 0 && w <= 16) { snprintf(t, sizeof(t), "{\"error\":\"wait\",\"wait\":%d}", (int)w); json(c, 429, t); return; }
    if (c->body_n != 6 || !same(S.code, c->body)) {
        S.wrong++;
        S.next_try = now() + (1 << S.wrong) / 2 + 1;    // 2, 3, 5, 9 seconds
        if (S.wrong >= WS_TRIES) { S.st.locked = 1; no(c, 423, "locked"); return; }
        snprintf(t, sizeof(t), "{\"error\":\"code\",\"left\":%d}", WS_TRIES - S.wrong);
        json(c, 403, t);
        return;
    }
    S.wrong = 0;
    device *d = S.who;
    for (int i = 1; i < WS_CLIENTS && d->token[0]; i++) if (!S.who[i].token[0] || S.who[i].seen < d->seen) d = S.who + i;
    unsigned char r[TOKEN / 2];
    S.h.random(r, sizeof(r));
    for (int i = 0; i < TOKEN / 2; i++) snprintf(d->token + 2 * i, 3, "%02x", r[i]);
    if (S.up_state == 4 && S.up_slot == (int)(d - S.who)) upload_end();       // the place of a device that is gone
    d->seen = now();
    snprintf(t, sizeof(t), "{\"token\":\"%s\"}", d->token);
    json(c, 200, t);
}

static int64_t needed(int kind, int64_t size) {         // a picture is there twice: spool file and library
    return kind == PHOTO ? size + (size > S.spool_high ? size - S.spool_high : 0) + ROOM : size + (64 << 10);
}
static int song_free(const char *name, char *path, size_t size) {       // a name that is not taken: "x.mp3", "x 2.mp3" ...
    const char *e = strrchr(name, '.');
    for (int i = 1; i < 100; i++) {
        struct stat s;
        if (i == 1) snprintf(path, size, "%s/%s", S.h.music, name);
        else snprintf(path, size, "%s/%.*s %d%s", S.h.music, (int)(e - name), name, i, e);
        if (lstat(path, &s)) return errno == ENOENT;
        if (i == 1 && !strcasecmp(e, ".lrc")) return S_ISREG(s.st_mode);       // must keep the name of its song
    }
    return 0;
}
/* First the question whether a file may come (small, answered at once), then the file itself. So a refusal never has to stop a running transfer. */
static void begin(conn *c, const char *q) {
    char kind[8], size[16], raw[1024], head[32], clean[NAME + 1], t[64];
    int64_t n;
    unsigned char h[12] = {0};
    if (!query(q, "kind", kind, sizeof(kind)) || !query(q, "size", size, sizeof(size)) || !number(size, &n) || !query(q, "head", head, sizeof(head)) ||
        (strcmp(kind, "photo") && strcmp(kind, "song"))) { no(c, 400, "request"); return; }
    int k = strcmp(kind, "photo") ? SONG : PHOTO;
    if (!query(q, "name", raw, sizeof(raw)) || !ws_clean_name(raw, clean, sizeof(clean))) { no(c, 400, "name"); return; }
    for (int i = 0; i < 12 && head[2 * i] && head[2 * i + 1]; i++) {
        int a = hex((unsigned char)head[2 * i]), b = hex((unsigned char)head[2 * i + 1]);
        if (a < 0 || b < 0) { no(c, 400, "request"); return; }
        h[i] = (unsigned char)(a << 4 | b);
    }
    const char *why = NULL;
    int status = 415;
    if (n < 24 || !(k == PHOTO ? ws_picture_kind(h) != NULL : ws_song_kind(clean, h))) why = "type";
    else if (n > (k == PHOTO ? WS_PHOTO_MAX : WS_SONG_MAX)) { why = "size"; status = 413; }
    else if ((S.up_state == 1 || S.up_state == 4) && (S.up_slot == c->slot || past(S.up_since, S.up_state == 1 ? 15 : WS_HOLD))) upload_end();     // its page has given that one up
    if (!why && S.up_state) { no(c, 409, "busy"); return; }     // nothing wrong: the page asks again
    if (!why && k == PHOTO && !S.h.photos_allowed()) { why = "photos"; status = 403; }
    if (!why && S.h.space() < needed(k, n)) { why = "space"; status = 507; }
    if (why) { trouble(why); no(c, status, why); return; }
    S.st.trouble[0] = 0;
    S.up_state = 1;
    S.up_kind = k;
    S.up_slot = c->slot;
    S.up_size = n;
    S.up_since = now();
    S.up_id++;
    snprintf(S.up_name, sizeof(S.up_name), "%s", clean);
    snprintf(t, sizeof(t), "{\"up\":%u}", (unsigned)S.up_id);
    json(c, 200, t);
}
/* The page lost its connection: how much is here, or how it ended. The old connection may still look alive on this side. */
static void upload_resume(conn *c, const char *q) {
    char id[16], t[64];
    int64_t n;
    if (!query(q, "up", id, sizeof(id)) || !number(id, &n)) { no(c, 400, "request"); return; }
    int mine = S.up_state && n == S.up_id && S.up_slot == c->slot;
    if (mine && S.up_state == 2) drop(S.c + S.up_conn);
    if (mine && (S.up_state == 1 || S.up_state == 4)) {
        S.up_since = now();
        snprintf(t, sizeof(t), "{\"at\":%lld}", S.up_state == 1 ? 0LL : (long long)S.up_got);
        json(c, 200, t);
    } else if (mine && S.up_state == 3) json(c, 200, "{\"saving\":1}");
    else if (n && n == S.last_id && S.last_slot == c->slot) { if (S.last_why[0]) no(c, 409, S.last_why); else json(c, 200, "{\"done\":1}"); }
    else no(c, 404, "gone");
}
static void upload_start(conn *c, const char *q, int64_t length) {
    char id[16], from[16], path[600];
    int64_t n, at = 0;
    if (!query(q, "up", id, sizeof(id)) || !number(id, &n) || (query(q, "at", from, sizeof(from)) && !number(from, &at)) || (S.up_state != 1 && S.up_state != 4) ||
        n != S.up_id || S.up_slot != c->slot || at != (S.up_state == 4 ? S.up_got : 0) || length != S.up_size - at) { no(c, 409, "request"); return; }
    if (S.up_state == 4) {
        S.up_state = 2;
        S.up_conn = (int)(c - S.c);
        c->state = UPLOAD;
        return;
    }
    if (S.up_kind == PHOTO) snprintf(path, sizeof(path), "%s", S.h.spool);
    else snprintf(path, sizeof(path), "%s/.hd2share.part", S.h.music);
    S.up_fd = open(path, O_RDWR | O_CREAT | O_NOFOLLOW | (S.up_kind == SONG ? O_TRUNC : 0), 0644);
    if (S.up_fd < 0) { S.up_state = 0; trouble("space"); no(c, 507, "space"); return; }
#ifdef F_NOCACHE
    fcntl(S.up_fd, F_NOCACHE, 1);                       // not a second time in memory
#endif
    S.up_state = 2;
    S.up_conn = (int)(c - S.c);
    S.up_got = S.up_at = S.up_fill = 0;
    snprintf(S.st.name, sizeof(S.st.name), "%s", S.up_name);
    S.st.total = S.up_size;
    S.st.done = 0;
    c->state = UPLOAD;
}
static int block_out(void) {
    for (int at = 0; at < S.up_fill;) {
        ssize_t k = pwrite(S.up_fd, S.block + at, (size_t)(S.up_fill - at), (off_t)(S.up_at + at));
        if (k <= 0) { if (k < 0 && errno == EINTR) continue; return 0; }
        at += (int)k;
    }
    S.up_at += S.up_fill;
    if (S.up_kind == PHOTO && S.up_at > S.spool_high) S.spool_high = S.up_at;
    S.up_fill = 0;
    return 1;
}
static void upload_fail(conn *c, int status, const char *why) { trouble(why); upload_last(why); upload_end(); no(c, status, why); }

static void upload_take(conn *c, const char *p, size_t n) {
    while (n) {
        size_t k = BLOCK - S.up_fill < (int)n ? (size_t)(BLOCK - S.up_fill) : n;
        memcpy(S.block + S.up_fill, p, k);
        int first = !S.up_at && S.up_got < 12;
        S.up_fill += (int)k;
        S.up_got += k;
        p += k;
        n -= k;
        if (first && S.up_got >= 12 && !(S.up_kind == PHOTO ? ws_picture_kind(S.block) != NULL : ws_song_kind(S.up_name, S.block))) { upload_fail(c, 415, "type"); return; }
        if (S.up_fill == BLOCK && !block_out()) { upload_fail(c, 507, "space"); return; }
    }
    S.st.done = S.up_got;
    if (S.up_got < S.up_size) return;
    S.who[c->slot].seen = now();
    if (!block_out() || (S.up_kind == PHOTO && ftruncate(S.up_fd, (off_t)S.up_size)) || fsync(S.up_fd)) { upload_fail(c, 507, "space"); return; }
    char path[600], part[600];
    if (S.up_kind == PHOTO) {
        S.spool_high = S.up_size;                       // the rest was cut off
        int fits = ws_picture_fits(S.up_fd, S.up_size);
        if (fits < 1) { upload_fail(c, fits ? 413 : 415, fits ? "pixels" : "type"); return; }
        close(S.up_fd);
        S.up_fd = -1;
        S.up_state = 3;
        S.up_since = now();
        S.up_ticket = S.tickets + 1 ? S.tickets + 1 : 1;     // the one that ask takes
        ask(c, WS_SAVE_PHOTO, S.h.spool, strlen(S.h.spool));
        return;
    }
    snprintf(part, sizeof(part), "%s/.hd2share.part", S.h.music);
    if (!song_free(S.up_name, path, sizeof(path)) || rename(part, path)) { upload_fail(c, 507, "space"); return; }
    S.up_state = 3;                                     // the file has its name: upload_end leaves it alone
    upload_last("");
    upload_end();
    S.st.songs++;
    json(c, 200, "{\"ok\":1}");
}

static int newest(const void *a, const void *b) { return strcmp((const char *)b, (const char *)a); }
static void list(conn *c, const char *q) {
    enum { MOST = 3000, WIDE = 42 };
    char t[16], path[600], *all = malloc(MOST * WIDE), *o = malloc(LISTED * 80 + 64);
    int64_t from = 0;
    int n = 0;
    if (!all || !o) { free(all); free(o); no(c, 507, "space"); return; }
    if (query(q, "from", t, sizeof(t))) number(t, &from);
    DIR *top = opendir(S.h.photos);
    for (struct dirent *e; top && (e = readdir(top));) {
        if (strlen(e->d_name) != 8) continue;
        snprintf(path, sizeof(path), "%s/%s", S.h.photos, e->d_name);
        struct stat s;
        DIR *d = lstat(path, &s) || !S_ISDIR(s.st_mode) ? NULL : opendir(path);
        for (struct dirent *f; d && (f = readdir(d)) && n < MOST;) {
            char id[300];
            snprintf(id, sizeof(id), "%s/%s", e->d_name, f->d_name);
            if (photo_id(id)) snprintf(all + n++ * WIDE, WIDE, "%s", id);
        }
        if (d) closedir(d);
    }
    if (top) closedir(top);
    qsort(all, (size_t)n, WIDE, newest);
    int k = sprintf(o, "{\"count\":%d,\"photos\":[", n), many = 0;
    for (int64_t i = from; i < n && i < from + LISTED; i++) {
        int64_t size = 0;
        snprintf(path, sizeof(path), "%s/%s", S.h.photos, all + i * WIDE);
        if (regular(path, &size)) k += sprintf(o + k, "%s{\"id\":\"%s\",\"size\":%lld}", many++ ? "," : "", all + i * WIDE, (long long)size);
    }
    strcpy(o + k, "]}");
    json(c, 200, o);
    free(all);
    free(o);
}

// ---- the Music folder: list and delete ----
enum { SONGS = 2000 };
static int song_name(const char *n) {                   // what we would take, and nothing hidden
    static const char *const kinds[] = {"mp3", "aac", "m4a", "wav", "caf", "aif", "aiff", "lrc"};
    for (const unsigned char *p = (const unsigned char *)n; *p;) { int k = *p < 0x20 || *p == '/' ? 0 : utf8(p); if (!k) return 0; p += k; }
    for (int i = 0; n[0] != '.' && i < 8; i++) if (!strcasecmp(ending(n), kinds[i])) return 1;
    return 0;
}
static int is_words(const char *n) { return !strcasecmp(ending(n), "lrc"); }
static int by_name(const void *a, const void *b) { return strcasecmp(*(char *const *)a, *(char *const *)b); }
static int music_names(char **all) {                    // plain files only, no links, no folders
    char path[600];
    int n = 0;
    DIR *d = opendir(S.h.music);
    for (struct dirent *e; d && (e = readdir(d)) && n < SONGS;) {
        if (!song_name(e->d_name) || snprintf(path, sizeof(path), "%s/%s", S.h.music, e->d_name) >= (int)sizeof(path)) continue;
        if (regular(path, NULL) && (all[n] = strdup(e->d_name))) n++;
    }
    if (d) closedir(d);
    qsort(all, (size_t)n, sizeof(*all), by_name);
    return n;
}
static void songs(conn *c) {
    static char *all[SONGS];                            // one thread
    int n = music_names(all);
    size_t room = 32, k;
    for (int i = 0; i < n; i++) room += 2 * strlen(all[i]) + 48;
    char *o = malloc(room), path[600];
    k = o ? (size_t)sprintf(o, "{\"songs\":[") : 0;
    for (int i = 0; i < n; i++) {
        int64_t size = 0;
        snprintf(path, sizeof(path), "%s/%s", S.h.music, all[i]);
        regular(path, &size);
        if (o) {
            k += (size_t)sprintf(o + k, "%s{\"name\":\"", i ? "," : "");
            for (const char *p = all[i]; *p; p++) { if (*p == '"' || *p == '\\') o[k++] = '\\'; o[k++] = *p; }
            k += (size_t)sprintf(o + k, "\",\"size\":%lld}", (long long)size);
        }
        free(all[i]);
    }
    if (!o) { no(c, 507, "space"); return; }
    strcpy(o + k, "]}");
    json(c, 200, o);
    free(o);
}
/* The name must be one that the folder itself lists: so no path and no link can be meant. */
static int in_music(conn *c, char *path, size_t size) {
    if (!c->body_n || strlen(c->body) != c->body_n || !song_name(c->body)) return 400;
    int found = 0;
    DIR *d = opendir(S.h.music);
    for (struct dirent *e; d && !found && (e = readdir(d));) found = !strcmp(e->d_name, c->body);
    if (d) closedir(d);
    if (!found || snprintf(path, size, "%s/%s", S.h.music, c->body) >= (int)size) return 404;
    return regular(path, NULL) ? 200 : 404;
}
static void delete_song(conn *c) {                      // nobody plays it any more
    static char *all[SONGS];
    char path[600];
    int s = in_music(c, path, sizeof(path));
    if (s != 200) { no(c, s, "gone"); return; }
    if (unlink(path)) { no(c, 500, "request"); return; }
    size_t base = strlen(c->body) - strlen(ending(c->body));     // with the dot
    int n = music_names(all), other = is_words(c->body);
    for (int i = 0; i < n; i++) if (!strncmp(all[i], c->body, base) && !strchr(all[i] + base, '.') && !is_words(all[i])) other = 1;
    for (int i = 0; i < n; i++) {                       // its words, unless another song of that name needs them
        if (!other && !strncmp(all[i], c->body, base) && !strcasecmp(all[i] + base, "lrc")) {
            snprintf(path, sizeof(path), "%s/%s", S.h.music, all[i]);
            unlink(path);
        }
        free(all[i]);
    }
    json(c, 200, "{\"ok\":1}");
}

static void route(conn *c, char *path, char *q, int post, int64_t length) {
    char t[256], id[64], file[600];
    if (!strcmp(path, "/api/login")) { if (post) login(c); else no(c, 405, "request"); return; }
    if (!strcmp(path, "/api/put") && post) { upload_start(c, q, length); return; }
    if (!strcmp(path, "/api/begin") && post) { begin(c, q); return; }
    if (!strcmp(path, "/api/resume") && post) { upload_resume(c, q); return; }
    if (!strcmp(path, "/api/text") && post) {
        for (const unsigned char *p = (const unsigned char *)c->body; p < (const unsigned char *)c->body + c->body_n;) {
            int k = *p ? utf8(p) : 0;
            if (!k) { no(c, 400, "type"); return; }
            p += k;
        }
        if (c->body_n) ask(c, WS_SET_TEXT, c->body, c->body_n); else no(c, 400, "type");
        return;
    }
    if (!strcmp(path, "/api/delete") && post) {
        int s = in_music(c, file, sizeof(file));
        if (s != 200) no(c, s, s == 400 ? "name" : "gone");
        else if (is_words(c->body)) delete_song(c);
        else ask(c, WS_RELEASE, file, strlen(file));
        return;
    }
    if (post) { no(c, 404, "request"); return; }
    if (!strcmp(path, "/api/songs")) { songs(c); return; }
    if (!strcmp(path, "/api/state")) {
        int64_t s = S.h.space();
        snprintf(t, sizeof(t), "{\"photos\":%d,\"stays\":%d,\"space\":%lld,\"photoMax\":%d,\"songMax\":%d,\"spool\":%lld}", !!S.h.photos_allowed(), !!S.h.stays(),
                 (long long)(s < 0 ? 0 : s), WS_PHOTO_MAX, WS_SONG_MAX, (long long)S.spool_high);
        json(c, 200, t);
    } else if (!strcmp(path, "/api/text")) ask(c, WS_GET_TEXT, "", 0);
    else if (!strcmp(path, "/api/picture")) ask(c, WS_GET_PICTURE, "", 0);
    else if (!strcmp(path, "/api/photos") || !strcmp(path, "/api/photo") || !strcmp(path, "/api/thumb")) {
        if (!S.h.photos_allowed()) { no(c, 403, "photos"); return; }
        if (!strcmp(path, "/api/photos")) { list(c, q); return; }
        int64_t size;
        if (!query(q, "id", id, sizeof(id)) || !photo_id(id)) { no(c, 400, "name"); return; }
        snprintf(file, sizeof(file), "%s/%s", S.h.photos, id);
        if (!regular(file, &size)) { no(c, 404, "gone"); return; }
        const char *e = ending(id);
        if (!strcmp(path, "/api/thumb")) { if (size > THUMB_MAX) no(c, 413, "pixels"); else ask(c, WS_THUMB, file, strlen(file)); return; }
        S.st.sent++;
        send_file(c, file, !strcasecmp(e, "png") ? "image/png" : !strcasecmp(e, "gif") ? "image/gif" : (e[0] | 32) == 't' ? "image/tiff" : "image/jpeg");
    } else no(c, 404, "request");
}

/* The head is complete. Who is not signed in gets the page, the code question, and nothing else. */
static void request(conn *c) {
    char method[8], target[2048], host[64], origin[80], length[24], token[TOKEN + 8], t[8];
    int64_t n = 0;
    c->slot = -1;
    if (memchr(c->head, 0, c->head_end) || sscanf(c->head, "%7s %2047s", method, target) != 2 || target[0] != '/' ||
        strncmp(c->head + strlen(method) + 1 + strlen(target), " HTTP/1.", 8)) { no(c, 400, "request"); return; }
    c->bare = !strcmp(method, "HEAD");
    int post = !strcmp(method, "POST");
    if (!post && !c->bare && strcmp(method, "GET")) { no(c, 405, "request"); return; }
    /* only under our own address: another web page cannot reach us with a name that points here, nor send its own requests */
    if (header(c, "Host", host, sizeof(host)) != 1 || strcasecmp(host, S.host)) { no(c, 403, "address"); return; }
    int o = header(c, "Origin", origin, sizeof(origin));
    if (o && (o != 1 || strncasecmp(origin, "http://", 7) || strcasecmp(origin + 7, S.host))) { no(c, 403, "address"); return; }
    if (header(c, "Transfer-Encoding", t, sizeof(t))) { no(c, 411, "request"); return; }
    int l = header(c, "Content-Length", length, sizeof(length));
    if ((l && (l != 1 || !number(length, &n))) || (post && !l)) { no(c, 411, "request"); return; }
    if (!post && n) { no(c, 400, "request"); return; }
    char *q = strchr(target, '?');
    if (q) *q++ = 0;
    if (!post && !strcmp(target, "/")) { send_file(c, S.h.page, "text/html; charset=utf-8"); return; }
    if (strncmp(target, "/api/", 5)) { no(c, 404, "request"); return; }
    int door = !strcmp(target, "/api/login"), put = !strcmp(target, "/api/put");
    if (!door) {
        int k = header(c, "X-Share", token, sizeof(token));
        for (int i = 0; k == 1 && i < WS_CLIENTS; i++) if (S.who[i].token[0] && same(S.who[i].token, token)) c->slot = i;
        if (c->slot < 0) { no(c, 401, "signin"); return; }
        S.who[c->slot].seen = now();
    }
    if (post && !put && n > (door ? 16 : WS_TEXT_MAX)) { no(c, 413, "size"); return; }
    size_t more = c->in - c->head_end;
    if ((int64_t)more > n) { no(c, 400, "request"); return; }
    if (post && !put && n) {
        if (!c->body && !(c->body = malloc((size_t)n + 1))) { no(c, 507, "space"); return; }
        c->body_n = (size_t)n;
        memcpy(c->body, c->head + c->head_end, more);
        c->body_got = more;
        c->body[more] = 0;
        if (more < c->body_n) { c->state = READ_BODY; return; }
    } else if (post && !put) { c->body = calloc(1, 1); if (!c->body) { drop(c); return; } }
    route(c, target, q ? q : (char *)"", post, n);
    if (c->state == UPLOAD && more) upload_take(c, c->head + c->head_end, more);
}
static void body_done(conn *c) {                        // the head was accepted before: the way to it again
    char method[8], target[2048];
    c->body[c->body_n] = 0;
    if (sscanf(c->head, "%7s %2047s", method, target) != 2) { drop(c); return; }
    char *q = strchr(target, '?');
    if (q) *q++ = 0;
    route(c, target, q ? q : (char *)"", 1, (int64_t)c->body_n);
}

// ---- the thread ----
static int again(void) { return errno == EAGAIN || errno == EWOULDBLOCK || errno == EINTR; }

static void readable(conn *c) {
    static char b[64 << 10];                            // one thread
    if (c->state == READ_HEAD) {
        ssize_t n = recv(c->fd, c->head + c->in, HEAD - c->in, 0);
        if (n <= 0) { if (!n || !again()) drop(c); return; }
        c->in += (size_t)n;
        c->head[c->in] = 0;
        c->since = now();
        char *e = NULL;
        for (size_t i = 0; i + 4 <= c->in && !e; i++) if (!memcmp(c->head + i, "\r\n\r\n", 4)) e = c->head + i;
        if (e) { c->head_end = (size_t)(e - c->head) + 4; request(c); }
        else if (c->in == HEAD) no(c, 431, "request");
        return;
    }
    size_t room = sizeof(b);
    if (c->state == READ_BODY && c->body_n - c->body_got < room) room = c->body_n - c->body_got;
    if (c->state == UPLOAD && S.up_size - S.up_got < (int64_t)room) room = (size_t)(S.up_size - S.up_got);
    ssize_t n = recv(c->fd, b, room, 0);
    if (n <= 0) { if (!n || !again()) drop(c); return; }
    if (c->state == DRAIN) { c->left += n; if (c->left > 4 << 20) drop(c); return; }    // "since" stays: a few seconds in all
    c->since = now();
    if (c->state == UPLOAD) { upload_take(c, b, (size_t)n); return; }
    memcpy(c->body + c->body_got, b, (size_t)n);
    c->body_got += (size_t)n;
    if (c->body_got == c->body_n) body_done(c);
}
static void writable(conn *c) {
    if (c->out_at == c->out_n) {
        if (c->tail) {
            free(c->out);
            c->out = c->tail;
            c->out_n = c->tail_n;
            c->out_at = 0;
            c->tail = NULL;
        } else if (c->left > 0) {                              // more of the file, in the same small buffer
            enum { PIECE = 16 << 10 };
            char *o = c->out_n < PIECE ? realloc(c->out, PIECE) : c->out;
            if (!o) { drop(c); return; }
            c->out = o;
            ssize_t n = read(c->file, o, c->left < PIECE ? (size_t)c->left : PIECE);
            if (n <= 0) { drop(c); return; }
            c->out_n = PIECE;                           // the buffer's size; what is in it stands at its end
            if (n < PIECE) memmove(o + PIECE - n, o, (size_t)n);
            c->out_at = (size_t)(PIECE - n);
            c->left -= n;
        } else {                                        // all said: wait until the other side has closed, or it may lose the answer
            shutdown(c->fd, SHUT_WR);
            c->state = DRAIN;
            c->left = 0;
            c->since = now();
            return;
        }
    }
    ssize_t n = send(c->fd, c->out + c->out_at, c->out_n - c->out_at, 0);
    if (n < 0) { if (!again()) drop(c); return; }
    c->out_at += (size_t)n;
    c->since = now();
}
static void answered(struct answer *a) {
    conn *c = NULL;
    for (int i = 0; i < CONNS; i++) if (S.c[i].state == WAIT && S.c[i].ticket == a->ticket) c = S.c + i;
    if (c) {
        if (c->asked == WS_SET_TEXT && a->status == 200) S.st.texts++;
        if (c->asked == WS_RELEASE && a->status == 200) delete_song(c);
        else if (a->status != 200) no(c, a->status, a->status == 423 ? "playing" : a->status == 403 ? "photos" : a->status == 404 ? "gone" : a->status == 413 ? "pixels" : "save");
        else if (a->data) {
            reply(c, 200, a->type, NULL, (int64_t)a->n);
            c->left = 0;
            if (c->state == SEND && !c->bare) { c->tail = a->data; c->tail_n = a->n; a->data = NULL; }
        }
        else json(c, 200, "{\"ok\":1}");
    }
    free(a->data);
}
static void *serve(void *unused) {
    (void)unused;
    while (!S.end) {
        fd_set r, w;
        FD_ZERO(&r);
        FD_ZERO(&w);
        int top = S.wake[0] > S.listener ? S.wake[0] : S.listener, full = 1;
        pthread_mutex_lock(&S.lock);
        FD_SET(S.wake[0], &r);
        for (int i = 0; i < CONNS; i++) {
            conn *c = S.c + i;
            if (c->state == FREE) { full = 0; continue; }
            if (c->state == SEND) FD_SET(c->fd, &w); else if (c->state != WAIT) FD_SET(c->fd, &r);
            if (c->fd > top) top = c->fd;
        }
        if (!full) FD_SET(S.listener, &r);              // else the next one waits in the system's queue
        pthread_mutex_unlock(&S.lock);
        struct timeval tv = {1, 0};
        if (select(top + 1, &r, &w, NULL, &tv) < 0) { if (errno != EINTR) usleep(100000); continue; }
        pthread_mutex_lock(&S.lock);
        if (FD_ISSET(S.wake[0], &r)) { char b[64]; while (read(S.wake[0], b, sizeof(b)) > 0) {} }
        while (S.answers) {
            struct answer *a = S.answers;
            S.answers = a->next;
            answered(a);
            free(a);
        }
        for (int i = 0; i < CONNS && !S.end; i++) {
            conn *c = S.c + i;
            if ((c->state == READ_HEAD || c->state == READ_BODY || c->state == UPLOAD || c->state == DRAIN) && FD_ISSET(c->fd, &r)) readable(c);
            else if (c->state == SEND && FD_ISSET(c->fd, &w)) writable(c);
            if (c->state != FREE && past(c->since, c->state == READ_HEAD ? 10 : c->state == DRAIN ? 4 : c->state == WAIT ? 90 : 30)) {
                if (c->state == WAIT) no(c, 504, "save"); else drop(c);
            }
        }
        if (S.up_state == 1 && past(S.up_since, 15)) upload_end();
        if (S.up_state == 4 && past(S.up_since, WS_HOLD)) { trouble("broken"); upload_last("gone"); upload_end(); }
        if (!full && !S.end && FD_ISSET(S.listener, &r)) {
            int f = accept(S.listener, NULL, NULL);
            if (f >= 0 && f < FD_SETSIZE) for (int i = 0; i < CONNS; i++) if (S.c[i].state == FREE) {
                conn *c = S.c + i;
                fcntl(f, F_SETFL, fcntl(f, F_GETFL) | O_NONBLOCK);
#ifdef SO_NOSIGPIPE
                int one = 1;
                setsockopt(f, SOL_SOCKET, SO_NOSIGPIPE, &one, sizeof(one));
#endif
                c->fd = f;
                c->state = READ_HEAD;
                c->since = now();
                f = -1;
                break;
            }
            if (f >= 0) close(f);
        }
        pthread_mutex_unlock(&S.lock);
    }
    return NULL;
}

// ---- from the app ----
static void set_code(const char code[7]) {
    snprintf(S.code, sizeof(S.code), "%.6s", code);
    S.wrong = 0;
    S.next_try = 0;
    S.st.locked = 0;
    memset(S.who, 0, sizeof(S.who));
}
int ws_start(const ws_host *host, const char *ip, int port, const char code[7]) {
    ws_stop();
    signal(SIGPIPE, SIG_IGN);
    struct sockaddr_in a = {0};
    a.sin_family = AF_INET;
    if (inet_pton(AF_INET, ip, &a.sin_addr) != 1 || a.sin_addr.s_addr == INADDR_ANY) return EINVAL;    // one address, never all
    a.sin_port = htons((uint16_t)port);
    int f = socket(AF_INET, SOCK_STREAM, 0), one = 1, e;
    if (f < 0) return errno;
    setsockopt(f, SOL_SOCKET, SO_REUSEADDR, &one, sizeof(one));
    for (int room = 128 << 10; setsockopt(f, SOL_SOCKET, SO_RCVBUF, &room, sizeof(room)) && room > 32 << 10;) room /= 2;      // goes on arriving while a block is written
    socklen_t n = sizeof(a);
    if (bind(f, (struct sockaddr *)&a, sizeof(a)) || listen(f, 16) || getsockname(f, (struct sockaddr *)&a, &n) || pipe(S.wake)) { e = errno; close(f); return e; }
    for (int i = 0; i < 2; i++) fcntl(S.wake[i], F_SETFL, O_NONBLOCK);
    fcntl(f, F_SETFL, O_NONBLOCK);
    pthread_mutex_lock(&S.lock);
    S.h = *host;
    S.listener = f;
    S.end = 0;
    int busy = S.up_state == 3;                         // the library still reads the last picture: the spool file is not free yet
    memset(&S.st, 0, sizeof(S.st));
    S.st.port = ntohs(a.sin_port);
    snprintf(S.host, sizeof(S.host), "%s:%d", ip, S.st.port);
    set_code(code);
    for (int i = 0; i < CONNS; i++) { memset(S.c + i, 0, sizeof(conn)); S.c[i].fd = S.c[i].file = -1; }
    if (!busy) { S.up_state = 2; S.up_kind = SONG; upload_end(); }      // a half song of an app that was ended in the middle
    int64_t have;
    S.spool_high = regular(S.h.spool, &have) ? have : 0;
    void *b = S.block;
    if (!b && posix_memalign(&b, 4096, BLOCK)) b = NULL;
    S.block = b;
    e = b ? pthread_create(&S.thread, NULL, serve, NULL) : ENOMEM;
    S.running = !e;
    pthread_mutex_unlock(&S.lock);
    if (e) { close(f); close(S.wake[0]); close(S.wake[1]); S.listener = S.wake[0] = S.wake[1] = -1; }
    return e;
}
void ws_stop(void) {
    if (!S.running) return;
    S.end = 1;
    ssize_t k = write(S.wake[1], "x", 1);
    (void)k;
    pthread_join(S.thread, NULL);
    pthread_mutex_lock(&S.lock);
    S.running = 0;
    close(S.listener);
    close(S.wake[0]);
    close(S.wake[1]);
    S.listener = S.wake[0] = S.wake[1] = -1;
    for (int i = 0; i < CONNS; i++) if (S.c[i].state != FREE) drop(S.c + i);
    if (S.up_state == 1 || S.up_state == 4) upload_end();
    while (S.answers) { struct answer *a = S.answers; S.answers = a->next; free(a->data); free(a); }
    memset(S.code, 0, sizeof(S.code));
    memset(S.who, 0, sizeof(S.who));
    free(S.block);
    S.block = NULL;
    S.st.port = S.st.devices = 0;
    pthread_mutex_unlock(&S.lock);
}
void ws_look(ws_state *s) {
    pthread_mutex_lock(&S.lock);
    S.st.devices = 0;                                   // a page in the background of its browser asks only once a minute
    for (int i = 0; i < WS_CLIENTS; i++) if (S.who[i].token[0] && !past(S.who[i].seen, 150)) S.st.devices++;
    *s = S.st;
    pthread_mutex_unlock(&S.lock);
}
void ws_new_code(const char code[7]) {
    pthread_mutex_lock(&S.lock);
    if (S.running) {
        set_code(code);
        for (int i = 0; i < CONNS; i++) if (S.c[i].state != FREE && S.c[i].slot >= 0 && S.c[i].state != READ_HEAD) drop(S.c + i);
        if (S.up_state == 1 || S.up_state == 4) upload_end();
    }
    pthread_mutex_unlock(&S.lock);
}
void ws_answer(uint32_t ticket, int status, const char *type, void *data, size_t n) {
    struct answer *a = malloc(sizeof(*a));
    pthread_mutex_lock(&S.lock);
    if (S.up_state == 3 && ticket == S.up_ticket) {     // the spool file is free again, also when the browser has gone meanwhile
        if (status == 200) S.st.photos++; else trouble(status == 403 ? "photos" : "save");
        upload_last(status == 200 ? "" : status == 403 ? "photos" : "save");
        upload_end();
    }
    if (a && S.running) {
        *a = (struct answer){NULL, ticket, status, type, data, n};
        struct answer **p = &S.answers;
        while (*p) p = &(*p)->next;
        *p = a;
        ssize_t k = write(S.wake[1], "x", 1);
        (void)k;
        a = NULL;
        data = NULL;
    }
    pthread_mutex_unlock(&S.lock);
    free(a);
    free(data);
}
