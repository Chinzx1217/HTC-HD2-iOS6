/* leo_wifi_night: the radio in the dark, after the network was left (leo_wifi_lock.h). No system calls: test.py runs it on the PC.
 * leo_wifi_night=1  the chip's fast clock stops (0 in its clock register, as the published driver of this chip does when it is idle) and
 *                   nobody asks the chip anything until the screen lights or somebody wants a search or a network
 * leo_wifi_night=2  also: after 15 minutes of that the radio is switched off, and on again when the screen lights
 * "Always keep Wi-Fi on", the cable, and data or sound over Wi-Fi (leo_wifi_lock_reason) stop both. */
#ifndef LEO_WIFI_NIGHT_H
#define LEO_WIFI_NIGHT_H
#include <stdint.h>
enum { LEO_NIGHT_AWAKE, LEO_NIGHT_REST, LEO_NIGHT_OFF };
enum { LEO_NIGHT_WAIT = 5, LEO_NIGHT_LONG = 900, LEO_NIGHT_TRIES = 3 }; /* the first two in seconds */
typedef struct { uint64_t since,next; uint32_t idle,tries; } leo_wifi_night;
/* every pass. idle = no network, none being joined, no search, nothing asked for; stay = one of the reasons above */
static inline int leo_wifi_night_step(leo_wifi_night *n,uint64_t now,int dark,int idle,int stay)
{
 if(!dark||!idle||stay){n->idle=0;return LEO_NIGHT_AWAKE;}
 if(!n->idle){n->idle=1;n->since=now;}
 if(now-n->since<LEO_NIGHT_WAIT*1000000000ULL)return LEO_NIGHT_AWAKE;
 return now-n->since>=LEO_NIGHT_LONG*1000000000ULL?LEO_NIGHT_OFF:LEO_NIGHT_REST;
}
/* the power save mode was asked for. 1 = it is so, or the third try did not help either: leave it; 0 = again in 5 seconds */
static inline int leo_wifi_night_power(leo_wifi_night *n,uint64_t now,int good)
{
 if(good||++n->tries>=LEO_NIGHT_TRIES)return 1;
 n->next=now+5000000000ULL;return 0;
}
#endif
