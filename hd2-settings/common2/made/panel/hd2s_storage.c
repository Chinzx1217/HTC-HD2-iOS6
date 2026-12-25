#include "hd2s_storage.h"

void hd2s_storage(unsigned flags, unsigned block, unsigned long long blocks, struct hd2s_storage *out)
{
	unsigned long long mb = block ? (blocks > ~0ull / block ? ~0ull : blocks * block) >> 20 : 0;
	out->on = (flags & HD2S_JOURNALED) != 0;
	out->free_mb = !out->on ? 0 : mb > 999999 ? 999999 : (int)mb;        /* without the storage the number would be memory, not card */
}
