#ifndef IOS6_LEO_ALERTS_H
#define IOS6_LEO_ALERTS_H
/* HTC HD2 vibration motor and notification light (IOS6LeoAlerts.cpp). */
class IOService;
void ios6leo_register_alerts(IOService *platform);
void ios6leo_alerts_tick(bool cableKnown,uint32_t cableRaw);         /* once a second, thread context */
void ios6leo_alerts_gauge(bool valid,uint32_t millivolts,int32_t milliamps);
extern "C" {
void ios6leo_motor_kill(void);                                       /* any context, also panic */
void ios6leo_vib_command(int ms,char *out,unsigned cap);             /* ms < 0: only report */
void ios6leo_led_command(unsigned mode,char *out,unsigned cap);      /* 0..3, 254 automatic, 255 report */
}
#endif
