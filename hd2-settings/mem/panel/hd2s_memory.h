/* The three numbers of the page's part "Memory", without UIKit: tested on the PC. Own code.
 * total = hw.memsize, what the kernel manages. free = pages with nothing in them that is needed: the kernel's free list and files
 * read ahead that nobody asked for yet (free_count of host_statistics has both). used = all the rest: wired, active and inactive
 * pages, the kernel with its tables, and files kept in memory because they were used before. */
#ifndef HD2S_MEMORY_H
#define HD2S_MEMORY_H
struct hd2s_memory { int total, used, free; };          /* MB, used + free = total */
/* 0 = the numbers make no sense, nothing is shown */
int hd2s_memory(unsigned long long bytes, unsigned long long free_pages, unsigned page, struct hd2s_memory *out);
#endif
