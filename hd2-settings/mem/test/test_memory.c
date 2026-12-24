#include "hd2s_memory.h"
#include "leo_ram.h"
#include <stdio.h>
static int bad;
#define IS(x) do { if (!(x)) { printf("WRONG line %d: %s\n", __LINE__, #x); bad = 1; } } while (0)
int main(void)
{
	struct hd2s_memory m;
	IS(hd2s_memory(0x0e700000ull, 0, 4096, &m) && m.total == 231 && m.used == 231 && m.free == 0);
	IS(hd2s_memory(0x0e700000ull, 2560, 4096, &m) && m.total == 231 && m.free == 10 && m.used == 221);
	IS(hd2s_memory(0x0e700000ull, 2559, 4096, &m) && m.free == 9 && m.used == 222);
	IS(hd2s_memory(0x0e700000ull, 231 * 256, 4096, &m) && m.free == 231 && m.used == 0);
	IS(!hd2s_memory(0x0e700000ull, 231 * 256 + 1, 4096, &m) && !m.total);            /* more free than there is */
	IS(!hd2s_memory(0x0e700000ull, 5, 0, &m) && !hd2s_memory(0, 0, 4096, &m) && !hd2s_memory(~0ull, 0, 4096, &m) && !hd2s_memory(0x0e700000ull, ~0ull, 4096, &m));
	for (unsigned long long mb = 1; mb < 600; ++mb)
		for (unsigned long long f = 0; f <= mb * 256; f += 37) IS(hd2s_memory(mb << 20, f, 4096, &m) && m.used + m.free == m.total && m.used >= 0 && m.total == (int)mb);
	IS(sizeof(struct leo_ram_state) == 32);
	puts(bad ? "memory: FAILED" : "memory: ALL OK");
	return bad;
}
