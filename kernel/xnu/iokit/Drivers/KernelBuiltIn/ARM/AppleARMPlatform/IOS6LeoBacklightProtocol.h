#ifndef IOS6_LEO_BACKLIGHT_PROTOCOL_H
#define IOS6_LEO_BACKLIGHT_PROTOCOL_H
#include <stdint.h>
/* Pinned CONFIG_HTCLEO_BACKLIGHT_LED=y: AUTO_BL_CTL {1,0}, BL_EN {0/1},
 * manual level step<<4 with step 0..9 (0x00..0x90).
 * RUN34 (Claude): iOS 1..1024 maps to the ten microP steps perceptually,
 * step = round(9*sqrt(level/1024)), so the iOS default 512 is step 6
 * instead of the linear step 5. Every nonzero level still lights the panel.
 * Caller holds the shared I2C lock across all commands. */
typedef int (*LeoMicropWrite)(void *,uint32_t,const uint8_t *,uint32_t);
static uint32_t leo_backlight_step(uint32_t level)
{
 /* Lowest level of each step k=1..9: ceil(1024*((k-0.5)/9)^2). */
 static const uint16_t first[9]={4,29,80,155,256,383,535,712,914};
 uint32_t step=0;
 while(step<9U && level>=first[step])++step;
 return step;
}
static int leo_microp_set_backlight(uint32_t level,LeoMicropWrite write,void *cookie)
{
 if(level>1024U||!write)return -1;
 uint8_t enable=level?1U:0U;if(!level)return write(cookie,0x26,&enable,1);
 uint8_t manual=(uint8_t)(leo_backlight_step(level)<<4),autoOff[2]={1,0};
 int r=write(cookie,0x23,autoOff,2);if(r)return r;
 r=write(cookie,0x26,&enable,1);if(r)return r;
 return write(cookie,0x22,&manual,1);
}
#endif
