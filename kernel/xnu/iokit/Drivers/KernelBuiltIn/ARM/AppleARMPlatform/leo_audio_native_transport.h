#ifndef LEO_AUDIO_NATIVE_TRANSPORT_H
#define LEO_AUDIO_NATIVE_TRANSPORT_H
#include <stddef.h>
#include <stdint.h>
#include "leo_audio_smem.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Observation boundary ONLY, despite the future-facing filename. This API
 * neither creates an uncached mapping nor opens SMD, writes SMSM, registers
 * IRQs, acknowledges peers, rings doorbells, or exports writable SMD callbacks.
 * OBSERVED means two compatible metadata copies, never transport readiness or
 * proof of an uninterrupted firmware epoch. A reset and reopen entirely between
 * reads can be invisible. EPOCH_LOST is a local continuity failure, not a remote
 * generation number. No recovery or automatic retry is supplied.
 *
 * Future mapping owner: exclusive lifetime lease; uncached SMEM physical
 * 0x00100000/1 MiB; synchronous bounded copy with ordered atomic aligned32-bit
 * metadata reads; full ARM barriers in fence; serialize observe/invalidate and
 * all map/IRQ teardown; latch observed reset, closure or mapping uncertainty.
 * The owner must separately solve IRQ/reset ownership before any SMD mutation.
 * Context, scratch buffers, output and watch must be mutually disjoint. Mapping
 * must not alias destinations. Callbacks may not write the mapping or log its
 * raw contents (SMEM can contain unrelated/private modem data).
 */
enum { LEO_NATIVE_OBSERVED=0,LEO_NATIVE_INVALID=-1,LEO_NATIVE_IO_ERROR=-2,
       LEO_NATIVE_LAYOUT=-3,LEO_NATIVE_UNSTABLE=-4,LEO_NATIVE_INVALIDATED=-5,
       LEO_NATIVE_PEER_RESET=-6,LEO_NATIVE_EPOCH_LOST=-7 };
enum {LEO_NATIVE_OWNER_RESET=1,LEO_NATIVE_OWNER_CLOSED=2,
      LEO_NATIVE_OWNER_MAPPING=3,LEO_NATIVE_OWNER_UNCERTAIN=4};
typedef struct {
 void *context;
 uint32_t span;
 int (*copy)(void *,uint32_t offset,uint8_t *destination,uint32_t bytes);
 void (*fence)(void *);
} leo_audio_native_transport_io;
typedef struct {
 struct leo_audio_smem_result discovery;
 uint32_t allocation_table_offset,smsm_offset,smsm_size,smsm[8];
} leo_audio_native_observation;
typedef struct {
 uint32_t initialized,invalid_reason,baseline_present;
 leo_audio_native_transport_io owner;
 leo_audio_native_observation baseline;
} leo_audio_native_transport;
void leo_audio_native_transport_init(leo_audio_native_transport *);
/* Nonzero owner reason latches invalidation. Not IRQ-safe without owner
 * serialization. Reinitializing creates only a new observation watch, never
 * permission to reuse DAL tokens or recover a firmware/SMD session. */
void leo_audio_native_transport_invalidate(leo_audio_native_transport *,uint32_t);
/* Exactly two full1 MiB copies into caller-owned scratch, no allocation/loops
 * waiting for a peer. copy returns0 only for a complete synchronous copy.
 * Nonzero errors latch the watch after I/O begins; later calls do no I/O.
 * Once memory-region bounds/disjointness can be validated, out is cleared even
 * if span/callback arguments are invalid. A bound owner's span/context/callback
 * change always latches failure, including NULL callbacks or an invalid span.
 * On pointer-range/alias failure no region is touched, so output may remain
 * unchanged. Scratch may contain
 * private bytes even on failure; its owner controls access and eventual wiping.
 */
int leo_audio_native_transport_observe(leo_audio_native_transport *,
 const leo_audio_native_transport_io *,uint8_t *,uint8_t *,size_t,
 leo_audio_native_observation *);
#ifdef __cplusplus
}
#endif
#endif
