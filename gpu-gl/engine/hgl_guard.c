/*
 * The way back. Before GL is offered a small file is written and forced to the card; it goes away once enough frames were shown.
 * If the process (or the phone) dies in between, the file is still there at the next start, and GL is not offered: QuartzCore
 * then uses its software renderer, as today. Without a file that can be written there is no GL at all.
 * To try again somebody has to remove the file.
 */
#include <fcntl.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#include "hgl.h"
#ifndef O_BINARY
#define O_BINARY 0
#endif

static char note[256];
static unsigned frames;

int hgl_guard_begin(const char *path)
{
	int fd, n, tries = 0;
	char c = 0;
	if (note[0]) return 1;              /* this process has it already */
	if (strlen(path) >= sizeof(note)) return 0;
	fd = open(path, O_RDONLY | O_BINARY);
	if (fd >= 0) {
		n = (int) read(fd, &c, 1);
		close(fd);
		tries = n == 1 && c >= '0' && c <= '9' ? c - '0' : HGL_GUARD_TRIES;     /* empty or odd: written while dying */
	}
	if (tries >= HGL_GUARD_TRIES) {
		hgl_log("the last start with GL did not get through: software renderer (remove %s to try again)", path);
		return 0;
	}
	fd = open(path, O_WRONLY | O_CREAT | O_TRUNC | O_BINARY, 0644);
	if (fd < 0) { hgl_log("%s cannot be written: no GL", path); return 0; }
	c = (char) ('1' + tries);
	n = (int) write(fd, &c, 1);
#if defined(__APPLE__)
	if (n == 1 && fsync(fd)) n = 0;
#endif
	if (close(fd) || n != 1) { hgl_log("%s cannot be written: no GL", path); return 0; }
	strcpy(note, path);
	frames = 0;
	return 1;
}

void hgl_guard_frame(void)
{
	if (!note[0] || frames > HGL_GUARD_FRAMES) return;
	if (++frames == HGL_GUARD_FRAMES) {
		if (unlink(note)) hgl_log("%s cannot be removed", note);
		else hgl_log("%u frames with GL: good", frames);
		frames++;
	}
}
