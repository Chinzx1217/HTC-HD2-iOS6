#ifndef LEO_AUDIO_SMEM_H
#define LEO_AUDIO_SMEM_H
#include <stddef.h>
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Offline metadata only. This API neither opens channels nor accesses MMIO.
 * Caller supplies a complete, immutable 1 MiB snapshot of physical SMEM
 * 0x00100000 and a disjoint result object. All offsets are snapshot-relative,
 * never dereferenceable pointers. A live/racing/stale copy proves no readiness.
 * Channel order: AudioQdsp (DAL_AQ_AUD/edge1), modem DAL00/edge0, RPCCALL/edge0.
 * Layout1 is v1 interleaved 8192-byte rings; layout2 is separate v2 FIFO item.
 * No CID is hardcoded. N_WAY_SMD layout matches the pinned HTCLEO kernel.
 */
enum leo_audio_smem_status {
 LEO_AUDIO_SMEM_OK=0, LEO_AUDIO_SMEM_INVALID=-1,
 LEO_AUDIO_SMEM_TRUNCATED=-2, LEO_AUDIO_SMEM_LAYOUT=-3,
 LEO_AUDIO_SMEM_MISSING=-4, LEO_AUDIO_SMEM_AMBIGUOUS=-5
};
struct leo_audio_smem_channel {
 uint32_t cid,ctype,layout,send_state_offset,recv_state_offset;
 uint32_t send_fifo_offset,recv_fifo_offset,fifo_size,send_state,recv_state;
 uint32_t send_head,send_tail,recv_head,recv_tail;
};
struct leo_audio_smem_result {
 uint32_t version[32],heap_initialized,heap_free_offset,heap_remaining;
 struct leo_audio_smem_channel channels[3];
};
/* Returns status above; any failure zeros *out (when out is nonnull).
 * Parsing uses byte loads: snapshot alignment and host byte order do not matter.
 */
int leo_audio_smem_discover(const uint8_t *,size_t,struct leo_audio_smem_result *);
#ifdef __cplusplus
}
#endif
#endif
