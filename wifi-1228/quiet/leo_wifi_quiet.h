/* leo_wifi_quiet=1: may a search for networks begin while we are joined? No system calls: test.py runs it on the PC.
 * Not joined: always, as before. Joined:
 *   the Wi-Fi page     two at once (the page opens; a saved network is touched), after that one more every five minutes
 *   Location Services  yes, they ask only while an app wants a place (their own library sets the distance)
 *   anybody else       yes: the monitor. The daemon never asks while joined.
 * Both of the first wait until the screen was not touched for two seconds, but eight seconds at most. */
#ifndef LEO_WIFI_QUIET_H
#define LEO_WIFI_QUIET_H
#include <stdint.h>
#define LEO_QUIET_S 1000000000ULL
enum { LEO_QUIET_OTHER, LEO_QUIET_PAGE, LEO_QUIET_PLACE };
enum { LEO_QUIET_GO, LEO_QUIET_WAIT, LEO_QUIET_NO };
enum { LEO_QUIET_MOST = 2, LEO_QUIET_MORE = 300, LEO_QUIET_STILL = 2, LEO_QUIET_PATIENCE = 8 }; /* the last three in seconds */
typedef struct { uint64_t moved,filled,asked; uint32_t events,used,known; } leo_wifi_quiet;
/* every pass; events = touch events since the start, down = a finger is on the glass */
static inline void leo_wifi_quiet_touch(leo_wifi_quiet *q,uint64_t now,uint32_t events,int down)
{
 if(q->known&&(down||events!=q->events))q->moved=now;
 q->known=1;q->events=events;
}
/* a search is asked for and has not begun. have = there is a list to show instead */
static inline int leo_wifi_quiet_ask(leo_wifi_quiet *q,uint64_t now,int joined,int have,uint32_t who)
{
 if(!joined||who==LEO_QUIET_OTHER){q->asked=0;return LEO_QUIET_GO;}
 if(!q->asked)q->asked=now;
 while(q->used&&now-q->filled>=LEO_QUIET_MORE*LEO_QUIET_S){--q->used;q->filled+=LEO_QUIET_MORE*LEO_QUIET_S;}
 if(who==LEO_QUIET_PAGE&&have&&q->used>=LEO_QUIET_MOST){q->asked=0;return LEO_QUIET_NO;}
 if(q->moved&&now-q->moved<LEO_QUIET_STILL*LEO_QUIET_S&&now-q->asked<LEO_QUIET_PATIENCE*LEO_QUIET_S)return LEO_QUIET_WAIT;
 q->asked=0;
 if(who==LEO_QUIET_PAGE){if(!q->used)q->filled=now;if(q->used<LEO_QUIET_MOST)++q->used;}
 return LEO_QUIET_GO;
}
#endif
