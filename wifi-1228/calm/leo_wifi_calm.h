/* leo_wifi_calm=1: how long the Wi-Fi worker sleeps between two looks at the chip, screen lit and connected. No system calls: test.py runs it on the PC.
 * Before, every frame we sent brought 0.3 s of looks 2 ms apart, also a single small one, and small ones never stop. Now the looks go apart in steps
 * after it, and close together again as soon as something comes in answer: with data flowing the rhythm is the old one.
 * Frames that come when we sent nothing in the last 0.3 s (other phones talking to everybody) do not count, as before. */
#ifndef LEO_WIFI_CALM_H
#define LEO_WIFI_CALM_H
#include <stdint.h>
typedef struct { uint64_t sent, moved; uint32_t frames; int on; } leo_wifi_calm;
/* frames: sent so far; work: units of work of this look. 0 = nothing going on, the usual pause */
static inline uint32_t leo_wifi_calm_ms(leo_wifi_calm *c,uint64_t now,uint32_t frames,int work)
{
 uint64_t since;
 if(frames!=c->frames){c->frames=frames;c->sent=c->moved=now;c->on=1;}
 else if(c->on&&work>0&&now-c->sent<300000000ULL)c->moved=now;
 if(!c->on)return 0;
 if(now-c->sent>=300000000ULL){c->on=0;return 0;}
 since=now-c->moved;
 return since<12000000ULL?2U:since<40000000ULL?4U:8U;
}
#endif
