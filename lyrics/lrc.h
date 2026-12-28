/* Lyrics with times (LRC): reading, and finding them in the tag of a song. Plain C, the same code runs in the PC tests. */
#ifndef HD2_LRC_H
#define HD2_LRC_H
#include <stddef.h>

/* UTF-8. The lines of one moment (words, how they are spoken, translation) are one entry, with \n between, in the order of the file; the
 * first three of them. A moment = the same time, or nearly: see lrc.c. */
enum { HD2_LYR_TOGETHER = 3 };
typedef struct { int ms; char *text; } hd2_lyr_line;

/* Lines sorted by time, or 0 if the text has no times. Free with hd2_lyr_free. */
int hd2_lyr_parse(const char *utf8, size_t n, hd2_lyr_line **out);
void hd2_lyr_free(hd2_lyr_line *lines, int count);
/* The last line that has begun `now` ms into the song, or -1 */
int hd2_lyr_at(const hd2_lyr_line *lines, int count, int now);
/* A text without times: marks like [ar:...] taken out. malloc */
char *hd2_lyr_plain(const char *utf8, size_t n);

enum { HD2_LYR_UTF8, HD2_LYR_UTF16LE, HD2_LYR_UTF16BE, HD2_LYR_GB18030, HD2_LYR_BIG5, HD2_LYR_SJIS };
/* How the bytes of a file are written; *skip = length of the mark in front */
int hd2_lyr_guess(const unsigned char *p, size_t n, size_t *skip);

/* The lyrics in the tag of an MP3 (ID3 USLT) or M4A file, as they stand there: malloc, *n bytes, *kind = -1 (use hd2_lyr_guess) or
 * one of the above. 0 = none. Reads the headers and the lyrics only, never the sound or the picture. */
unsigned char *hd2_lyr_tag(int fd, size_t *n, int *kind);
#endif
