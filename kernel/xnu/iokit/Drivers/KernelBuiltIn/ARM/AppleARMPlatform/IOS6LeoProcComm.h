#ifndef IOS6_LEO_PROC_COMM_H
#define IOS6_LEO_PROC_COMM_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
int ios6leo_proc_comm_init(void);
uint32_t ios6leo_clock_mask(uint32_t,uint32_t);
int ios6leo_proc_comm(uint32_t,uint32_t *,uint32_t *,uint32_t *);
#ifdef __cplusplus
}
#endif
#endif
