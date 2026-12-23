#ifndef LEO_AUDIO_SMD_H
#define LEO_AUDIO_SMD_H
#include <stdint.h>
#include "leo_audio_smem.h"
#ifdef __cplusplus
extern "C" {
#endif
/* Platform adapter is intentionally not implemented yet. It must map the actual
 * SMEM without caching, provide ordered/atomic 32-bit register accesses and full
 * ARM memory barriers, and ring the source-backed modem/DSP doorbell. Caller
 * serializes all operations and owns the mapping for this channel's lifetime.
 * Adapter copies must complete synchronously and cannot alias client buffers.
 * Only SMEM discovery channels0/1 (DAL) are supported, not RPCCALL packets.
 */
typedef struct {
    void *context;
    uint32_t span;
    uint32_t (*read32)(void *,uint32_t);
    void (*write32)(void *,uint32_t,uint32_t);
    void (*write8)(void *,uint32_t,uint8_t);
    void (*read_buffer)(void *,uint32_t,uint8_t *,uint32_t);
    void (*write_buffer)(void *,uint32_t,const uint8_t *,uint32_t);
    void (*fence)(void *);
    void (*kick)(void *,uint32_t edge);
} leo_audio_smd_io;
typedef struct {
    struct leo_audio_smem_channel descriptor;
    leo_audio_smd_io io;
    uint32_t failed;
} leo_audio_smd_channel;
enum {LEO_SMD_OK=0,LEO_SMD_AGAIN=1,LEO_SMD_INVALID=-1,
      LEO_SMD_CAPACITY=-2,LEO_SMD_PROTOCOL=-3,LEO_SMD_CLOSED=-4};
/* Requires prior successful offline discovery; validates ranges again against
 * adapter span. It does not open/initialize/reset the channel or trust saved
 * head/tail/state fields. A failed bind invalidates *channel.
 */
int leo_audio_smd_bind(leo_audio_smd_channel *,const struct leo_audio_smem_result *,
                       uint32_t role,const leo_audio_smd_io *);
/* Whole DAL frame, no partial head publication or blocking waits. A full FIFO
 * returns AGAIN. Caller must combine this with the DAL transaction deadline.
 */
int leo_audio_smd_send(leo_audio_smd_channel *,const uint8_t *,uint32_t);
/* One complete DAL frame. Partial input returns AGAIN; insufficient capacity
 * returns CAPACITY. Both leave the read tail unchanged. On error written=0;
 * bytes in caller's output buffer may have changed and must be discarded.
 * Peer reset/invalid ring indices poison the channel: never retry that instance.
 * Closed/live reset races cannot be fully solved without SMSM epoch tracking;
 * this layer rechecks open state before publication but is not a reset protocol.
 */
int leo_audio_smd_receive(leo_audio_smd_channel *,uint8_t *,uint32_t,uint32_t *written);
#ifdef __cplusplus
}
#endif
#endif
