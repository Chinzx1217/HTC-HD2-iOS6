#ifndef IOS7_LEO_TOUCH_WIRE_H
#define IOS7_LEO_TOUCH_WIRE_H
#include <stdint.h>
/* iOS 6 IOKit IOHIDEventCreateData/CreateWithData contract. The stock
 * 10B500 reader (unslid 0x31d2329c) reads a 16-byte timestamp/options/count
 * header, then native 104-byte digitizers. Sender ID is not serialized.
 * The old iOS 7 28/88 layout made the reader treat options as a body size. */
struct __attribute__((packed)) LeoHIDHeader {
 uint64_t timeStamp;
 uint32_t options,eventCount;
};
struct LeoHIDDigitizer {
 uint32_t size,type,reservedBeforeOptions[2],options;
 uint8_t depth,reserved[3];
 uint32_t reservedBeforePosition[2];
 int32_t x,y,z;
 uint32_t index,transducerType,identity,eventMask,childEventMask,buttons;
 int32_t pressure,auxiliaryPressure,twist;
 uint32_t orientationType;
 int32_t quality,density,irregularity,majorRadius,minorRadius;
};
struct __attribute__((packed)) LeoHIDPacket {
 LeoHIDHeader header;
 LeoHIDDigitizer hand,finger;
};
typedef char LeoHIDHeader16[(sizeof(LeoHIDHeader)==16)?1:-1];
typedef char LeoHIDDigitizer104[(sizeof(LeoHIDDigitizer)==104)?1:-1];
typedef char LeoHIDPacket224[(sizeof(LeoHIDPacket)==224)?1:-1];
typedef char LeoHIDCount12[(__builtin_offsetof(LeoHIDHeader,eventCount)==12)?1:-1];
typedef char LeoHIDDepth20[(__builtin_offsetof(LeoHIDDigitizer,depth)==20)?1:-1];
typedef char LeoHIDX32[(__builtin_offsetof(LeoHIDDigitizer,x)==32)?1:-1];
/* Only validated real portrait reports may reach this serializer. The caller
 * suppresses idle-up reports and commits previousDown only after enqueue.
 * No guessed display UUID, client identity or gesture metadata is inserted. */
static bool leo_touch_make_hid_packet(uint32_t x,uint32_t y,uint32_t down,
 bool previousDown,uint64_t timestamp,uint64_t sender,LeoHIDPacket *packet)
{
 if(!packet || x>=480U || y>=800U || down>1U || !timestamp || !sender)return false;
 if(!down && !previousDown)return false;
 uint32_t options=1U|16U|0x80000U|(down?0x30000U:0U);
 uint32_t mask=4U|(down!=(unsigned)previousDown?3U:0U);
 if(down && !previousDown)mask|=1U<<5;
 LeoHIDPacket zero={};*packet=zero;
 packet->header.timeStamp=timestamp;
 packet->header.options=options;packet->header.eventCount=2;
 LeoHIDDigitizer hand={};hand.size=sizeof(hand);hand.type=11;
 hand.options=options|2U;
 hand.x=(int32_t)(x*65536U/479U);hand.y=(int32_t)(y*65536U/799U);
 hand.transducerType=3;hand.eventMask=hand.childEventMask=mask;
 packet->hand=hand;
 LeoHIDDigitizer finger=hand;finger.options=options;finger.depth=1;
 /* Native iOS 6 CreateDigitizerFingerEvent (0x31d21ce8) passes type 0x22;
  * its quality orientation uses fixed-point 1.0 and five-unit radii. */
 finger.index=1;finger.identity=1;finger.transducerType=0x22;finger.childEventMask=0;
 finger.pressure=down?65536:0;finger.orientationType=2;
 finger.quality=finger.density=finger.irregularity=65536;
 finger.majorRadius=finger.minorRadius=5*65536;
 packet->finger=finger;return true;
}
#endif
