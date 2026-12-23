#ifndef IOS6_LEO_BUTTON_WIRE_H
#define IOS6_LEO_BUTTON_WIRE_H
#include <stdint.h>
/* Stock physical AppleM68Buttons: type3 body40B; unlike the userspace
 * constructor, physical dispatch preserves options0 (native Lock path). */
struct LeoButtonPacket {
 uint64_t timeStamp;uint32_t headerOptions,eventCount;
 uint32_t size,type,reserved0,reserved1,options;
 uint8_t depth,reserved[3];uint64_t sender;
 uint16_t page,usage;uint32_t down;
};
typedef char LeoButtonPacket56[sizeof(LeoButtonPacket)==56?1:-1];
typedef char LeoButtonUsage48[__builtin_offsetof(LeoButtonPacket,page)==48?1:-1];
/* The iPhone ringer switch: telephony page 11, usage 0x2e. A level, not a press:
 * 1 = ring, 0 = silent. backboardd reports each change to SpringBoard and
 * asks for the present level with copyEvent when it starts. */
#define LEO_RINGER_USAGE 0x2eU
static int leo_button_packet(uint32_t usage,uint32_t down,uint64_t time,
 uint64_t sender,LeoButtonPacket *p)
{
 if(!p||down>1U||!time||!(usage==0x40U||usage==0x30U||usage==0xe9U||usage==0xeaU||usage==LEO_RINGER_USAGE))return 0;
 LeoButtonPacket zero={};*p=zero;p->timeStamp=time;p->eventCount=1;
 p->size=40;p->type=3;p->sender=sender;p->page=usage==LEO_RINGER_USAGE?11:12;p->usage=(uint16_t)usage;p->down=down;return 1;
}
/* Native IOHIDLib copyEvent filter uses the same 16+40 serialized form.
 * Query only the four real buttons and the ringer level; no wildcard/foreign usage is invented. */
static int leo_button_filter_usage(const void *input,uint32_t bytes,uint32_t *usage)
{
 if(!input||!usage||bytes!=sizeof(LeoButtonPacket))return 0;
 LeoButtonPacket filter;__builtin_memcpy(&filter,input,sizeof(filter));
 if(filter.eventCount!=1U||filter.size!=40U||filter.type!=3U||filter.depth||
    (filter.options&~1U)||!((filter.page==12U&&(filter.usage==0x40U||filter.usage==0x30U||filter.usage==0xe9U||filter.usage==0xeaU))||
    (filter.page==11U&&filter.usage==LEO_RINGER_USAGE)))return 0;
 *usage=filter.usage;return 1;
}
struct LeoButtonFIFO {LeoButtonPacket events[32];uint32_t head,count,captured;};
static int leo_button_capture(LeoButtonFIFO *f,uint32_t mask,uint64_t time,uint64_t sender)
{
 if(!f||f->head>=32||f->count>32||mask>15||f->captured>15||!time)return 0;
 uint32_t diff=mask^f->captured,need=0;for(unsigned i=0;i<4;i++)if(diff&(1U<<i))++need;
 if(need>32U-f->count)return 0;
 static const uint32_t usages[4]={0x40,0x30,0xe9,0xea};
 for(unsigned i=0;i<4;i++)if(diff&(1U<<i)){
  unsigned pos=(f->head+f->count)%32U;
  if(!leo_button_packet(usages[i],(mask>>i)&1U,time,sender,&f->events[pos]))return 0;
  ++f->count;
 }
 f->captured=mask;return 1;
}
static int leo_button_ringer(LeoButtonFIFO *f,uint32_t ring,uint64_t time,uint64_t sender)
{
 if(!f||f->head>=32||f->count>=32||!leo_button_packet(LEO_RINGER_USAGE,ring,time,sender,&f->events[(f->head+f->count)%32U]))return 0;
 ++f->count;return 1;
}
static int leo_button_peek(const LeoButtonFIFO *f,LeoButtonPacket *p)
{if(!f||!p||f->head>=32||!f->count||f->count>32)return 0;*p=f->events[f->head];return 1;}
static void leo_button_pop(LeoButtonFIFO *f)
{if(f&&f->head<32&&f->count&&f->count<=32){f->head=(f->head+1U)%32U;--f->count;}}
#endif
