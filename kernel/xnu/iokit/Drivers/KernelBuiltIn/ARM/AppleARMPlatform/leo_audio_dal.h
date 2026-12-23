#ifndef LEO_AUDIO_DAL_H
#define LEO_AUDIO_DAL_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif

/* QDSP6_1550 synchronous DAL subset, byte format pinned in RUN45 docs.
 * Not a transport, audio device, completion callback or playback API.
 * One owner must serialize access. Times are monotonic nanoseconds. Buffer
 * arguments must not overlap each other or the client. Local tokens are opaque
 * IDs, not pointers: allocate a new never-reused token after timeout/failure.
 * No automatic reconnect: DAL has no request sequence number on this wire.
 */
enum { LEO_DAL_OK=0, LEO_DAL_PENDING=1, LEO_DAL_FRAME=2,
       LEO_DAL_IGNORED=3, LEO_DAL_INVALID=-1, LEO_DAL_TIMEOUT=-2,
       LEO_DAL_REJECTED=-3, LEO_DAL_STATE=-4 };
enum { LEO_DAL_DETACHED=0, LEO_DAL_ATTACHING=1, LEO_DAL_READY=2,
       LEO_DAL_CALLING=3, LEO_DAL_FAILED=4 };
enum { LEO_DAL_HEADER=16, LEO_DAL_BODY_MAX=512, LEO_DAL_FRAME_MAX=528 };
typedef struct {
    uint32_t length, ddi, prototype, msgid, source, destination;
    uint8_t body[LEO_DAL_BODY_MAX];
} leo_audio_dal_frame;
typedef struct {
    uint32_t local, remote, phase, ddi, prototype, reply_length;
    uint64_t deadline;
    uint8_t reply[LEO_DAL_BODY_MAX];
} leo_audio_dal_client;

/* decode never modifies frame until complete; consumed=0 for incomplete/invalid.
 * Caller retains partial input and may pass coalesced frames in a loop.
 * Only zero priority/async-bit headers are supported by this initial subset;
 * async event messages (0xc0) are decoded, but never dispatched/executed here.
 */
int leo_audio_dal_decode(const uint8_t *, uint32_t, leo_audio_dal_frame *, uint32_t *consumed);
int leo_audio_dal_init(leo_audio_dal_client *, uint32_t local_token);
/* Named ATTACH matches dal_attach_ex: AudioQdsp for device 0x02000028.
 * name excludes trailing NUL, maximum 63 bytes; service_name remains zero.
 * Plain attach is for original unnamed ACDB/ADIE calls, not AudioQdsp.
 */
int leo_audio_dal_attach_ex(leo_audio_dal_client *, uint32_t device,
    const uint8_t *name, uint32_t name_length, uint64_t now, uint64_t timeout,
    uint8_t *out, uint32_t capacity, uint32_t *written);
int leo_audio_dal_attach(leo_audio_dal_client *, uint32_t device,
    uint64_t now, uint64_t timeout, uint8_t *out, uint32_t capacity, uint32_t *written);
int leo_audio_dal_call(leo_audio_dal_client *, uint32_t ddi, uint32_t prototype,
    const uint8_t *body, uint32_t size, uint64_t now, uint64_t timeout,
    uint8_t *out, uint32_t capacity, uint32_t *written);
/* Matching replies transfer raw bytes, not interpreted DDI success. A successful
 * ATTACH only discovers a remote handle; it does not establish audio playback.
 * Invalid framing poisons an outstanding client; unrelated valid frames do not.
 */
int leo_audio_dal_receive(leo_audio_dal_client *, const uint8_t *, uint32_t,
    uint64_t now, uint32_t *consumed);
int leo_audio_dal_tick(leo_audio_dal_client *, uint64_t now);
#ifdef __cplusplus
}
#endif
#endif
