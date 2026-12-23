#ifndef IOS6_LEO_BACKGROUND_THREAD_H
#define IOS6_LEO_BACKGROUND_THREAD_H
#include <kern/thread.h>
/* Exact private XNU API from osfmk/kern/thread.h. IOKit must not enable
 * MACH_KERNEL_PRIVATE merely to create a background worker. */
#ifdef __cplusplus
extern "C" {
#endif
extern kern_return_t kernel_thread_start_priority(thread_continue_t,void *,integer_t,thread_t *);
#ifdef __cplusplus
}
#endif
/* Pinned to osfmk/kern/sched.h BASEPRI_DEFAULT (31); the host regression
 * checks equality against that native macro without exporting private headers. */
enum { IOS6_LEO_BACKGROUND_THREAD_PRIORITY=31 };
#endif
