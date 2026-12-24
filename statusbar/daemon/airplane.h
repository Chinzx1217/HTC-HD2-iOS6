#ifndef LEO_AIRPLANE_H
#define LEO_AIRPLANE_H
/* the driver's states (leo_wifi_runtime.h) and one of our own */
enum { LEO_AIR_NO_DRIVER = -1, LEO_AIR_RADIO_OFF, LEO_AIR_STARTING, LEO_AIR_IDLE, LEO_AIR_JOINING, LEO_AIR_CONNECTED, LEO_AIR_FAULT };
struct leo_airplane { int phase, count, again, age; };
extern int leo_airplane_step(struct leo_airplane *, int on, int state, int busy, int (*order)(int off));
#endif
