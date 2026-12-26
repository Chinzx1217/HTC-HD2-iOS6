/* pc_host PAGE DIR PORT CODE [SECONDS]      the phone's server on the PC, for tests and pictures of the web page. Only on 127.0.0.1.
 * DIR has DCIM, Music, and space.txt (free bytes), allowed.txt (photo permission 1/0), slow.txt (ms for each thing the app is asked).
 * Lines on stdin: "look", "code NNNNNN", "stop", "start NNNNNN", "quit". */
#include "../app/share.h"
#include <pthread.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

static char dir[400], page[400], photos[440], music[440], spool[440], text[WS_TEXT_MAX + 1] = "Hello from the phone \xe4\xbd\xa0\xe5\xa5\xbd";
static size_t text_n;
static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

static int64_t value(const char *name, int64_t other) {
    char p[500];
    long long v = other;
    snprintf(p, sizeof(p), "%s/%s", dir, name);
    FILE *f = fopen(p, "r");
    if (f) { if (fscanf(f, "%lld", &v) != 1) v = other; fclose(f); }
    return v;
}
static void rnd(void *to, size_t n) { FILE *f = fopen("/dev/urandom", "rb"); if (!f || fread(to, 1, n, f) != n) abort(); fclose(f); }
static int64_t space(void) { return value("space.txt", 20 << 20); }
static int allowed(void) { return (int)value("allowed.txt", 1); }
static int stays(void) { return 0; }
static void *whole(const char *path, size_t *n) {
    FILE *f = fopen(path, "rb");
    if (!f) return NULL;
    fseek(f, 0, SEEK_END);
    *n = (size_t)ftell(f);
    rewind(f);
    void *d = malloc(*n + 1);
    if (fread(d, 1, *n, f) != *n) abort();
    fclose(f);
    return d;
}
typedef struct { int what; uint32_t ticket; char *text; size_t n; } job;
static void *work(void *v) {
    job *j = v;
    usleep((useconds_t)value("slow.txt", 5) * 1000);
    pthread_mutex_lock(&lock);
    size_t n = 0;
    if (j->what == WS_SAVE_PHOTO) {
        static int count = 1;
        char p[600];
        struct stat s;
        void *d = whole(j->text, &n);
        do snprintf(p, sizeof(p), "%s/100APPLE/IMG_%04d.JPG", photos, count++); while (!stat(p, &s));
        FILE *f = fopen(p, "wb");
        if (f) { fwrite(d, 1, n, f); fclose(f); }
        free(d);
        ws_answer(j->ticket, f ? 200 : 500, NULL, NULL, 0);
    } else if (j->what == WS_RELEASE) {                 // playing.txt = name of the song that is playing
        char p[600];
        snprintf(p, sizeof(p), "%s/playing.txt", dir);
        char *d = whole(p, &n);
        if (d) d[n] = 0;
        ws_answer(j->ticket, d && n && !strcmp(strrchr(j->text, '/') + 1, d) ? 423 : 200, NULL, NULL, 0);
        free(d);
    } else if (j->what == WS_SET_TEXT) {
        memcpy(text, j->text, j->n);
        text[text_n = j->n] = 0;
        ws_answer(j->ticket, 200, NULL, NULL, 0);
    } else if (j->what == WS_GET_TEXT) {
        char *o = malloc(6 * text_n + 60), *q = o + sprintf(o, "{\"picture\":1,\"text\":\"");
        for (size_t i = 0; i < text_n; i++) {
            unsigned char c = (unsigned char)text[i];
            if (c < 0x20 || c == '"' || c == '\\') q += sprintf(q, "\\u%04x", c); else *q++ = (char)c;
        }
        q += sprintf(q, "\"}");
        ws_answer(j->ticket, 200, "application/json; charset=utf-8", o, (size_t)(q - o));
    } else {
        char p[600];
        snprintf(p, sizeof(p), "%s/clip.png", dir);
        void *d = whole(j->what == WS_THUMB ? j->text : p, &n);
        ws_answer(j->ticket, d ? 200 : 404, j->what == WS_THUMB ? "image/jpeg" : "image/png", d, n);
    }
    pthread_mutex_unlock(&lock);
    free(j->text);
    free(j);
    return NULL;
}
static void ask(int what, uint32_t ticket, const char *t, size_t n) {
    job *j = malloc(sizeof(*j));
    *j = (job){what, ticket, malloc(n + 1), n};
    memcpy(j->text, t, n);
    j->text[n] = 0;
    pthread_t th;
    if (pthread_create(&th, NULL, work, j)) abort();
    pthread_detach(th);
}

int main(int argc, char **argv) {
    if (argc > 1 && !strcmp(argv[1], "names")) {        // names HEXNAME HEAD ...: "usable|clean name|song kind"
        for (int i = 2; i + 1 < argc; i += 2) {
            char o[121];
            unsigned char h[12] = {0};
            char in[2000] = "";
            for (size_t n = 0; argv[i][2 * n]; n++) { unsigned v; if (sscanf(argv[i] + 2 * n, "%2x", &v) != 1) abort(); in[n] = (char)v; }
            memcpy(h, argv[i + 1], strlen(argv[i + 1]) > 12 ? 12 : strlen(argv[i + 1]));
            int k = ws_clean_name(in, o, sizeof(o));
            printf("%d|%s|%d\n", k, o, ws_song_kind(o, h));
        }
        return 0;
    }
    if (argc < 5) return 2;
    snprintf(page, sizeof(page), "%s", argv[1]);
    snprintf(dir, sizeof(dir), "%s", argv[2]);
    snprintf(photos, sizeof(photos), "%s/DCIM", dir);
    snprintf(music, sizeof(music), "%s/Music", dir);
    snprintf(spool, sizeof(spool), "%s/spool", dir);
    text_n = strlen(text);
    ws_host h = {page, photos, music, spool, rnd, space, allowed, stays, ask};
    int e = ws_start(&h, "127.0.0.1", atoi(argv[3]), argv[4]);
    ws_state s;
    ws_look(&s);
    printf("start %d port %d\n", e, s.port);
    fflush(stdout);
    char l[100];
    while (fgets(l, sizeof(l), stdin)) {
        l[strcspn(l, "\r\n")] = 0;
        if (!strcmp(l, "quit")) break;
        if (!strncmp(l, "code ", 5)) ws_new_code(l + 5);
        if (!strcmp(l, "stop")) ws_stop();
        if (!strncmp(l, "start ", 6)) printf("%d ", ws_start(&h, "127.0.0.1", atoi(argv[3]), l + 6));
        ws_look(&s);
        printf("{\"port\":%d,\"devices\":%d,\"photos\":%d,\"songs\":%d,\"texts\":%d,\"sent\":%d,\"locked\":%d,\"name\":\"%s\",\"trouble\":\"%s\",\"active\":%d}\n",
               s.port, s.devices, s.photos, s.songs, s.texts, s.sent, s.locked, s.name, s.trouble, s.active);
        fflush(stdout);
    }
    ws_stop();
    usleep(300000);
    return 0;
}
