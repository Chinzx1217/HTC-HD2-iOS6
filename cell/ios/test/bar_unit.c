/* one statusbar.c with its own names; -DP=old_ or new_ , -DFILE_="..." */
#define J2(a, b) a##b
#define J(a, b) J2(a, b)
#define N(x) J(P, x)
#define mach_msg N(mach_msg)
#define leo_statusbar_tick N(tick)
#include FILE_
extern int fail_post, posts;
extern unsigned char last[0x7c8];
int mach_msg(void *m, int a, leo_u32 size, leo_u32 b, leo_u32 c, leo_u32 d, leo_u32 e)
{
	(void)a; (void)b; (void)c; (void)d; (void)e;
	const leo_u32 *w = m;
	if (fail_post) return 1;
	if (size != 52 || w[5] != 0x80f0 || w[8] != sizeof data || w[12] != sizeof data) return 1;
	++posts;
	memcpy(last, data, sizeof data);
	return 0;
}
