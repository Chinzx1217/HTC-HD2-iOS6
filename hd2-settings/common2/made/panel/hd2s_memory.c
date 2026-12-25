#include "hd2s_memory.h"

int hd2s_memory(unsigned long long bytes, unsigned long long free_pages, unsigned page, struct hd2s_memory *out)
{
	unsigned long long free;
	out->total = out->used = out->free = 0;
	if (!page || bytes < 1 << 20 || bytes >> 40 || free_pages >> 32) return 0;
	free = free_pages * page;
	if (free > bytes) return 0;
	out->total = (int)(bytes >> 20);
	out->free = (int)(free >> 20);
	out->used = out->total - out->free;
	return 1;
}
