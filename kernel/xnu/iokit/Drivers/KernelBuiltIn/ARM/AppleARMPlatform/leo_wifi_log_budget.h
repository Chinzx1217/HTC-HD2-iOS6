#ifndef LEO_WIFI_LOG_BUDGET_H
#define LEO_WIFI_LOG_BUDGET_H
#include <stdint.h>
#include "leo_log_format.h"
/* Pure caller-owned lifetime budget for the existing logger worker.
 * No IO, allocation, producer consumption or retry scheduling. The caller must
 * append first and acknowledge only the actual successful sector write.
 * Stop before the final192 sectors reserved for faults/graphics observations. */
#define LEO_WIFI_LOG_DATA_LIMIT 31U
#define LEO_WIFI_LOG_STOP_SECTOR (LEO_LOG_SECTORS-192U)
enum leo_wifi_log_action { LEO_WIFI_LOG_NONE=0,LEO_WIFI_LOG_DATA=1,LEO_WIFI_LOG_QUOTA=2 };
struct leo_wifi_log_budget { uint32_t data_records,quota_noted,last_sequence; };
static inline uint32_t leo_wifi_log_next(const struct leo_wifi_log_budget *b,
 uint32_t sector,uint32_t sequence){
 if(!b||sector>=LEO_WIFI_LOG_STOP_SECTOR||!sequence||sequence==b->last_sequence||
    b->data_records>LEO_WIFI_LOG_DATA_LIMIT||b->quota_noted)return LEO_WIFI_LOG_NONE;
 return b->data_records<LEO_WIFI_LOG_DATA_LIMIT?LEO_WIFI_LOG_DATA:LEO_WIFI_LOG_QUOTA;
}
static inline int leo_wifi_log_complete(struct leo_wifi_log_budget *b,
 uint32_t sector,uint32_t sequence,uint32_t action,int appended){
 if(appended!=1||action==LEO_WIFI_LOG_NONE||action!=leo_wifi_log_next(b,sector,sequence))return 0;
 if(action==LEO_WIFI_LOG_DATA)++b->data_records;else b->quota_noted=1;
 b->last_sequence=sequence;return 1;
}
#endif
