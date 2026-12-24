#ifndef IOS6_LEO_TOUCH_TIMES_H
#define IOS6_LEO_TOUCH_TIMES_H
#include <stdint.h>
/* Measured touch delays and a recorder of raw reports. Both stay off until the serial
 * command asks for them ("touch delay", "touch record"); no boot argument needed.
 * Times in microseconds:
 *  line   the panel's line was last seen high -> read starts (the report waited at most this)
 *  read   the I2C read of nine bytes
 *  queue  read finished -> event in iOS's queue
 *  total  line + read + queue
 *  taken  event in the queue -> backboardd took it, seen at the next look (at most this)
 *  gap    between two events of one touch */
enum {LEO_TIME_LINE,LEO_TIME_READ,LEO_TIME_QUEUE,LEO_TIME_TOTAL,LEO_TIME_TAKEN,LEO_TIME_GAP,LEO_TIME_KINDS};
enum {LEO_TOUCH_RECORDS=512};
typedef struct LeoTouchTimes {
 uint32_t on,recording,records;
 uint64_t highNs,readNs,readEndNs,sentNs;
 uint32_t waiting,tail,down;
 uint32_t count[LEO_TIME_KINDS],least[LEO_TIME_KINDS],most[LEO_TIME_KINDS];
 uint64_t sum[LEO_TIME_KINDS];
 struct {uint32_t ms;uint8_t raw[9];} record[LEO_TOUCH_RECORDS];
} LeoTouchTimes;

static inline void leo_times_add(LeoTouchTimes *t,uint32_t kind,uint64_t from,uint64_t to)
{
 if(!from || to<from || to-from>4000000000ULL)return;
 uint32_t us=(uint32_t)(to-from)/1000U;
 if(!t->count[kind] || us<t->least[kind])t->least[kind]=us;
 if(us>t->most[kind])t->most[kind]=us;
 t->sum[kind]+=us;++t->count[kind];
}
static inline void leo_times_line(LeoTouchTimes *t,uint64_t now,uint32_t high)
{if(high)t->highNs=now;}
/* After every poll: it read a report (result 1) or only looked at the line. */
static inline void leo_times_read(LeoTouchTimes *t,uint64_t begin,uint64_t end,uint32_t high,int result)
{
 if(result!=1){leo_times_line(t,begin,high);return;}
 t->readNs=begin;t->readEndNs=end;
 if(high)t->highNs=0; /* read although the line was high: no waiting time known */
}
static inline void leo_times_sent(LeoTouchTimes *t,uint64_t now,uint32_t tail,uint32_t down)
{
 leo_times_add(t,LEO_TIME_LINE,t->highNs,t->readNs);
 leo_times_add(t,LEO_TIME_READ,t->readNs,t->readEndNs);
 leo_times_add(t,LEO_TIME_QUEUE,t->readEndNs,now);
 leo_times_add(t,LEO_TIME_TOTAL,t->highNs,now);
 if(t->down)leo_times_add(t,LEO_TIME_GAP,t->sentNs,now);
 t->highNs=t->readNs=t->readEndNs=0;t->sentNs=now;t->tail=tail;t->waiting=1;t->down=down;
}
static inline void leo_times_taken(LeoTouchTimes *t,uint64_t now,uint32_t head)
{
 if(!t->waiting || head!=t->tail)return;
 t->waiting=0;leo_times_add(t,LEO_TIME_TAKEN,t->sentNs,now);
}
static inline void leo_times_record(LeoTouchTimes *t,uint64_t now,const uint8_t raw[9])
{
 if(t->records>=LEO_TOUCH_RECORDS){t->recording=0;return;}
 t->record[t->records].ms=(uint32_t)(now/1000000ULL);
 for(int i=0;i<9;i++)t->record[t->records].raw[i]=raw[i];
 ++t->records;
}
#endif
