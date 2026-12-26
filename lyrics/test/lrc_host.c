/* lrc_host FILE            lines of a .lrc in UTF-8: "ms<TAB>text", \n as |
 * lrc_host -g FILE         guessed coding and length of the mark
 * lrc_host -t FILE OUT     lyrics of a song's tag into OUT, prints "kind size"
 * lrc_host -p FILE         the text without marks
 * lrc_host -a FILE MS...   index of the line at each time */
#include "../lrc.h"
#include <fcntl.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/mman.h>
#include <unistd.h>

int main(int c, char **v)
{
	const char *mode = c > 2 && v[1][0] == '-' ? v[1] : "";
	const char *file = v[*mode ? 2 : 1];
	int fd = open(file, O_RDONLY);
	if (fd < 0) return 2;
	if (!strcmp(mode, "-t")) {
		size_t n = 0;
		int kind = -9;
		unsigned char *p = hd2_lyr_tag(fd, &n, &kind);
		if (!p) { puts("none"); return 0; }
		FILE *f = fopen(v[3], "wb");
		fwrite(p, 1, n, f);
		fclose(f);
		printf("%d %u\n", kind, (unsigned)n);
		free(p);
		return 0;
	}
	/* the bytes end right before a page that may not be read: one step too far stops the test */
	size_t n = (size_t)lseek(fd, 0, SEEK_END), page = 65536, room = (n + page - 1) / page * page;
	char *all = mmap(0, room + page, PROT_READ | PROT_WRITE, MAP_PRIVATE | MAP_ANONYMOUS, -1, 0), *p = all + room - n;
	if (all == MAP_FAILED || mprotect(all + room, page, PROT_NONE) || pread(fd, p, n, 0) != (ssize_t)n) return 2;
	if (!strcmp(mode, "-g")) {
		size_t skip;
		int k = hd2_lyr_guess((unsigned char *)p, n, &skip);
		printf("%d %u\n", k, (unsigned)skip);
	} else if (!strcmp(mode, "-p")) {
		char *t = hd2_lyr_plain(p, n);
		fputs(t, stdout);
		free(t);
	} else {
		hd2_lyr_line *l;
		int k = hd2_lyr_parse(p, n, &l);
		if (*mode) for (int i = 3; i < c; ++i) printf("%d\n", hd2_lyr_at(l, k, atoi(v[i])));
		else for (int i = 0; i < k; ++i) {
			printf("%d\t", l[i].ms);
			for (char *t = l[i].text; *t; ++t) putchar(*t == '\n' ? '|' : *t);
			putchar('\n');
		}
		hd2_lyr_free(l, k);
	}
	return 0;
}
