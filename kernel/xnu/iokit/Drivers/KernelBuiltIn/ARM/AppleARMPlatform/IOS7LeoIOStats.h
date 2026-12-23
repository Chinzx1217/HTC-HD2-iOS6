#ifndef IOS7LEO_IO_STATS_H
#define IOS7LEO_IO_STATS_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
/* Storage counters for the SD boot log (BOOTIO). Monotonic, sampled without
 * a lock: values are diagnostic, not a consistent snapshot. */
struct ios7leo_io_stats {
 /* IOS7LeoSDCC2 ordinary reads */
 uint64_t sd_requests,sd_sectors,sd_busy_ns,sd_multi_reads,sd_multi_failures;
 uint32_t sd_restarts,sd_multi_ok,sd_fast_result,sd_diag_status,sd_diag_words,sd_diag_left;
 int32_t sd_fast_status,sd_last_multi_error,sd_diag_stop;
 /* IOS7LeoHFSFile reads */
 uint64_t file_requests,file_sectors,file_bulk_reads,file_bulk_sectors,file_single_sectors,file_overlay_sectors;
};
void ios7leo_sd_io_snapshot(struct ios7leo_io_stats *);
void ios7leo_root_io_snapshot(struct ios7leo_io_stats *);
#ifdef __cplusplus
}
#endif
#endif
