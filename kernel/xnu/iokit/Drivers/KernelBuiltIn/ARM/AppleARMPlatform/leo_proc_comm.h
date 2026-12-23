#ifndef LEO_PROC_COMM_H
#define LEO_PROC_COMM_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* One process-lifetime state and lock shared by ALL native mailbox clients.
 * A post-doorbell timeout poisons the broker even if a late DONE appears. */
struct leo_proc_state {int uncertain;};
struct leo_proc_io {
 void *cookie;
 uint32_t (*read)(void *,unsigned);
 void (*write)(void *,unsigned,uint32_t);
 void (*doorbell)(void *);
 uint64_t (*now_ns)(void *);
 void (*yield)(void *);
 int (*lock)(void *);
 void (*unlock)(void *);
 uint32_t poll_bound;
};
/* leo_sd_result-compatible errors; status=UINT32_MAX when no completed reply. */
int leo_proc_call(const struct leo_proc_io *,struct leo_proc_state *,uint32_t,uint32_t *,uint32_t *,uint32_t *);
#ifdef __cplusplus
}
#endif
#endif
