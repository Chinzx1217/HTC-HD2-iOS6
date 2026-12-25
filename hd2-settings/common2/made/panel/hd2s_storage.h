#ifndef HD2S_STORAGE_H
#define HD2S_STORAGE_H
/* The permanent storage (ios6/HD2DATA.BIN) as the page sees it: only then the root volume has a journal, ROOTFS.HFS alone never has one.
 * flags, block size and free blocks as statfs("/") gives them. */
#define HD2S_JOURNALED 0x00800000u
struct hd2s_storage { int on, free_mb; };
void hd2s_storage(unsigned flags, unsigned block, unsigned long long blocks, struct hd2s_storage *out);
#endif
