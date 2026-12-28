/* Our own copy of the layout while the dock has five. Why: a SpringBoard without this library (the kernel leaves it out after three quick ends, until the
 * phone is switched off and on) takes four, puts the fifth app on a page and saves that at once; a folder at that place goes with its name and order.
 * The library removes its copy whenever a dock of four is saved while it runs. So: a copy of five beside a file of four = saved without the library.
 * No iOS in it: test/dockcopy_test.c runs it on the PC. */
#ifndef DOCKCOPY_H
#define DOCKCOPY_H
#include <stdio.h>
#include <string.h>
enum { LAYOUT_MAX = 65536 };
enum { DOCK_LEAVE, DOCK_COPY, DOCK_RESTORE, DOCK_FORGET };

/* icons in the dock of the file and of our copy, -1 = no such file; start = SpringBoard has not read its file yet.
 * No file = "Reset Home Screen Layout": the owner wants Apple's layout, so the copy goes */
static int dock_step(long file, long copy, int start)
{
    if (file > 4)
        return DOCK_COPY;
    if (copy < 0)
        return DOCK_LEAVE;
    return start && file >= 0 && copy > 4 ? DOCK_RESTORE : DOCK_FORGET;
}

/* bytes read; -1 = not there, LAYOUT_MAX = too long for us */
static long layout_read(const char *path, unsigned char *to)
{
    FILE *f = fopen(path, "rb");
    long n;

    if (!f)
        return -1;
    n = (long)fread(to, 1, LAYOUT_MAX, f);
    (void)fclose(f);
    return n;
}

/* the old file stays until the new one is whole */
static int layout_write(const char *path, const char *part, const unsigned char *from, long n)
{
    FILE *f = fopen(part, "wb");
    int ok;

    if (!f)
        return 0;
    ok = (long)fwrite(from, 1, (size_t)n, f) == n;
    ok = !fclose(f) && ok;
    ok = ok && !rename(part, path);
    if (!ok)
        (void)remove(part);
    return ok;
}
#endif
