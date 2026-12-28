/* Lyrics on the lock screen: which size a song gets, and where a line is broken. Plain C, no phone needed: tested by test/run_pc.py. */
#ifndef HD2_LYRFIT_H
#define HD2_LYRFIT_H

/* Sizes in points for 1, 2 and 3 lines at one time: to begin with, and the smallest. Nothing is below 13. */
static const signed char LYR_START[3][3] = { { 17 }, { 16, 14 }, { 15, 13, 13 } }, LYR_LEAST[3][3] = { { 14 }, { 14, 13 }, { 14, 13, 13 } };

/* One size for the whole song: the largest where nine of ten lines fit into `wide`. w = widths at the size `start` */
static int lyr_size(const float *w, int count, int start, int least, float wide)
{
    int s = start, i, more;

    for (; s > least; s--) {
        for (i = more = 0; i < count; i++)
            more += w[i] * (float)s / (float)start > wide;
        if (more * 10 <= count)
            break;
    }
    return s;
}

static int lyr_wide(unsigned c) { return c >= 0x2e80 && !(c >= 0xac00 && c <= 0xd7ff) && !(c >= 0xdc00 && c < 0xe000); }       /* Korean has blanks */

static int lyr_one_of(unsigned c, const unsigned short *all)
{
    while (*all && *all != c)
        all++;
    return *all != 0;
}

/* Two rows of nearly the same width: the letter where the second begins, 0 = no place. *blank = 1: s[result - 1] is the blank between them.
 * At a blank, or between two Chinese or Japanese letters: not in front of a comma or a small kana, not behind an opening bracket, and
 * rather not in front of kana, which is often a particle. */
static int lyr_break(const unsigned short *s, int n, int *blank)
{
    static const unsigned short not_first[] = { 0x3001, 0x3002, 0xff0c, 0xff01, 0xff1f, 0x300d, 0x300f, 0xff09, 0x30fc, 0x2026, 0xff1a, 0xff1b, 0x3005, 0x301c, 0xff5e,
        0x3041, 0x3043, 0x3045, 0x3047, 0x3049, 0x3063, 0x3083, 0x3085, 0x3087, 0x30a1, 0x30a3, 0x30a5, 0x30a7, 0x30a9, 0x30c3, 0x30e3, 0x30e5, 0x30e7, 0x3093, 0x30f3, 0 },
        not_last[] = { 0x300c, 0x300e, 0xff08, '(', 0 };
    int all = 0, left = 0, best = 0, at = 0, i;

    for (i = 0; i < n; i++)
        all += lyr_wide(s[i]) ? 2 : 1;
    for (i = 0; i < n; left += lyr_wide(s[i]) ? 2 : 1, i++) {
        int right = all - left, score, space = s[i] == ' ' || s[i] == 0x3000;

        if (!i || i == n - 1)
            continue;
        if (!space && (!lyr_wide(s[i]) || lyr_one_of(s[i], not_first) || lyr_one_of(s[i - 1], not_last)))
            continue;
        if (space)
            right -= s[i] == ' ' ? 1 : 2;
        score = (left > right ? left : right) + (space ? 0 : s[i] >= 0x3040 && s[i] < 0x30a0 ? 8 : 4);
        if (!at || score < best) {
            best = score;
            at = space ? i + 1 : i;
            *blank = space;
        }
    }
    return at;
}
#endif
