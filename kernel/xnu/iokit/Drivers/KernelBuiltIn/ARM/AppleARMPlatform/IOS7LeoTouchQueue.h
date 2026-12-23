#ifndef IOS7_LEO_TOUCH_QUEUE_H
#define IOS7_LEO_TOUCH_QUEUE_H
#include <stdint.h>

enum { LEO_TOUCH_QUEUE_CAPACITY = 4096U, LEO_TOUCH_QUEUE_ENTRY_HEADER = 4U };

static void leo_touch_queue_store_size(uint8_t *entry,uint32_t size)
{
 /* The original ARM32 IODataQueue reader consumes a little-endian UInt32. */
 entry[0]=(uint8_t)size;entry[1]=(uint8_t)(size>>8);
 entry[2]=(uint8_t)(size>>16);entry[3]=(uint8_t)(size>>24);
}

/* Caller serializes producers and owns writerTail. The consumer may modify
 * every shared byte at any time; only one bounded head snapshot participates
 * in address/capacity decisions. Neither shared queueSize nor shared tail is
 * an input. The final head reread is only a notification predicate.
 * barrier provides acquire ordering after head capture and release ordering
 * before publishing the completed entry's tail; notify sends the usual Mach
 * data-available message. Both hooks execute synchronously under caller lock. */
template <typename QueueWord>
static bool leo_touch_queue_enqueue(volatile QueueWord *readerHead,
 volatile QueueWord *publishedTail,uint8_t *entries,QueueWord *writerTail,
 const void *data,uint32_t dataSize,void (*barrier)(void *),
 void (*notify)(void *),void *cookie)
{
 /* XNU's ARM UInt32 is unsigned long, while stdint's uint32_t is unsigned
  * int. Preserve each actual pointer type instead of aliasing through casts. */
 typedef char QueueWordMustBe32Bits[(sizeof(QueueWord)==4)?1:-1];
 (void)sizeof(QueueWordMustBe32Bits);
 if(!readerHead || !publishedTail || !entries || !writerTail || !data ||
    !barrier || !notify || !dataSize || (dataSize&3U) ||
    dataSize>LEO_TOUCH_QUEUE_CAPACITY-LEO_TOUCH_QUEUE_ENTRY_HEADER)return false;
 const QueueWord head=*readerHead,tail=*writerTail;
 if(head>LEO_TOUCH_QUEUE_CAPACITY || tail>LEO_TOUCH_QUEUE_CAPACITY ||
    (head&3U) || (tail&3U))return false;
 barrier(cookie);
 const uint32_t entrySize=dataSize+LEO_TOUCH_QUEUE_ENTRY_HEADER;
 uint32_t offset=tail,nextTail;
 bool wrapped=false;
 if(tail>=head){
  if(entrySize<=LEO_TOUCH_QUEUE_CAPACITY-tail)nextTail=tail+entrySize;
  else if(head>entrySize){offset=0;nextTail=entrySize;wrapped=true;}
  else return false;
 }else{
  if(head-tail<=entrySize)return false;
  nextTail=tail+entrySize;
 }
 if(wrapped && LEO_TOUCH_QUEUE_CAPACITY-tail>=LEO_TOUCH_QUEUE_ENTRY_HEADER)
  leo_touch_queue_store_size(entries+tail,dataSize);
 leo_touch_queue_store_size(entries+offset,dataSize);
 const uint8_t *source=(const uint8_t *)data;
 for(uint32_t n=0;n<dataSize;++n)
  entries[offset+LEO_TOUCH_QUEUE_ENTRY_HEADER+n]=source[n];
 barrier(cookie);
 *writerTail=nextTail;
 *publishedTail=nextTail;
 /* Preserve the empty/drained-during-write wakeup rule. This untrusted read
  * only decides whether to notify; it never selects a kernel address. */
 if(head==tail || *readerHead==tail)notify(cookie);
 return true;
}
#endif
