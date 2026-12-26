/* The web server of Wi-Fi Share. Plain C and POSIX, so the same file is built for the phone and for the PC tests.
 * One thread of its own, nothing in it waits for the system: slow things are asked for with ws_host.ask and come back with ws_answer. */
#ifndef SHARE_H
#define SHARE_H
#include <stddef.h>
#include <stdint.h>

enum { WS_SAVE_PHOTO, WS_SET_TEXT, WS_GET_TEXT, WS_GET_PICTURE, WS_THUMB,
    WS_RELEASE };                       // text = path of a song that is to be deleted: 200 = nobody plays it, 423 = it is playing     // what is asked for
enum {
    WS_PHOTO_MAX = 10 << 20, WS_SONG_MAX = 40 << 20, WS_TEXT_MAX = 64 << 10,
    WS_TRIES = 5,                       // wrong codes until the code is dead
    WS_CLIENTS = 6,                     // devices that may be signed in at the same time
};

typedef struct {
    const char *page;                   // file of the web page
    const char *photos;                 // folder DCIM
    const char *music;                  // folder Music
    const char *spool;                  // one file, used again for every picture: written over, never beside itself
    void (*random)(void *to, size_t n);
    int64_t (*space)(void);             // bytes that may still be written safely
    int (*photos_allowed)(void);        // 1 yes, 0 no
    int (*stays)(void);                 // 1 = files are still there after a restart
    /* text: file path or UTF-8 text, only valid during the call. Must return at once;
     * ws_answer comes later from another thread, never from inside this call. */
    void (*ask)(int what, uint32_t ticket, const char *text, size_t n);
} ws_host;

typedef struct {
    int port, devices, photos, songs, texts, sent;      // devices: signed in and heard of in the last minute
    int locked, active;                 // active: somebody was here in the last two minutes
    char name[128];                     // what is arriving now; empty = nothing
    int64_t done, total;
    char trouble[16];                   // last refusal: "space" "size" "type" "broken" "photos" ...; empty = none
} ws_state;

int ws_start(const ws_host *host, const char *ip, int port, const char code[7]);      // 0, or errno. port 0: any free one
void ws_stop(void);                     // everything closed when it returns, half files are gone
void ws_look(ws_state *s);
void ws_new_code(const char code[7]);   // also ends all signed in devices
/* status = HTTP status. data is freed with free() by the server; NULL with 200 means "done". */
void ws_answer(uint32_t ticket, int status, const char *type, void *data, size_t n);

/* parts that are tested alone */
int ws_clean_name(const char *in, char *out, size_t size);      // out: one safe file name; 0 = nothing usable left
int ws_song_kind(const char *name, const unsigned char head[12]);       // 1 = name and contents belong together
const char *ws_picture_kind(const unsigned char head[12]);      // "image/jpeg" ... or NULL
int ws_picture_fits(int fd, int64_t size);      // 1 yes, 0 damaged, -1 too many pixels for this phone
#endif
