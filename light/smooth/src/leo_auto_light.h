#ifndef LEO_AUTO_LIGHT_H
#define LEO_AUTO_LIGHT_H
/* Automatic brightness, the arithmetic only: no bus, no lock, no clock of its own.
 *
 * iOS 6.1.6 on this phone uses its older plug-in (Backlight.plugin). That one only
 * ever makes the screen brighter: after each change it sets the lower limit to -1,
 * so less light is taken over at the next unlock, not before. So this does the part
 * between sensor and lamp. iOS is told "full sun" all the time (ambient 1.0), which
 * makes what it asks for a plain function of the slider; here its own curve is laid
 * in again with the real light:
 *   screen = slider and ambient, weights 0.1 and 0.9 (IOKit, read from 6.1.6)
 * What iOS dims on top of that stays a factor. */
#include <stdint.h>

enum {LEO_AUTO_REST_MS=1000,LEO_AUTO_UP_MS=300,LEO_AUTO_DOWN_MS=500,LEO_AUTO_OFF_MS=5000,
 LEO_AUTO_DARK_MS=3000,        /* this long darker before the screen follows */
 LEO_AUTO_ROOM=512,            /* ambient 0.5: an ordinary room, also when nothing is known */
 LEO_AUTO_LUX=10240,           /* told to iOS; its curve gives 1.0 from 5000 on */
 LEO_AUTO_FADE_UP=7,LEO_AUTO_FADE_DOWN=18}; /* ticks of 20 ms for one of the nine lamp steps */

typedef struct LeoAutoLight {
 uint32_t slider,sliderKnown,asked; /* what iOS last wrote */
 uint32_t on;                       /* the switch in Settings, seen from what iOS asks for */
 uint32_t ambient,known;            /* 0..1024, the light the screen now follows */
 int side;uint32_t count,since,best;/* a change that is not believed yet */
 uint32_t quick;                    /* samples left after the screen came on */
 uint32_t brighter,darker;
} LeoAutoLight;

/* Sensor value to ambient. The left column is HTC's level table for this phone.
 * iOS's own curve needs true lux, which nobody has measured here, and it moves less
 * than one lamp step between a dim and a bright room. This one is steeper. */
static uint32_t leo_auto_ambient(uint32_t raw)
{
 static const uint16_t at[10]={0,5,20,45,70,150,240,330,425,515},to[10]={0,154,338,492,532,666,778,881,973,1024};
 uint32_t i=0;
 if(raw>=at[9])return to[9];
 while(raw>=at[i+1U])++i;
 return to[i]+(uint32_t)(to[i+1U]-to[i])*(raw-at[i])/(uint32_t)(at[i+1U]-at[i]);
}
/* iOS's level for ambient 0 and 1, times 10. */
static void leo_auto_ends(uint32_t slider,uint32_t *low,uint32_t *high)
{
 if(slider>1024U)slider=1024U;
 if(slider<=512U){*low=slider;*high=18U*slider+512U;}
 else{*low=18U*slider-8704U;*high=slider+9216U;}
}
/* The level for the lamp instead of the one iOS asks for. */
static uint32_t leo_auto_level(const LeoAutoLight *l,uint32_t ambient)
{
 uint32_t low,high,value;
 if(!l->asked||!l->on||!l->sliderKnown)return l->asked;
 leo_auto_ends(l->slider,&low,&high);
 value=(uint32_t)(((uint64_t)l->asked*(low*(1024U-ambient)+high*ambient))/((uint64_t)high*1024U));
 return value<1U?1U:value>1024U?1024U:value;
}
static uint32_t leo_auto_output(const LeoAutoLight *l){return leo_auto_level(l,l->known?l->ambient:(uint32_t)LEO_AUTO_ROOM);}
/* iOS wrote `asked`. With the switch off that is the slider itself, with it on the
 * slider at ambient 1.0. Anything else is a dimmed screen: the switch stays as it was. */
static void leo_auto_request(LeoAutoLight *l,uint32_t asked)
{
 uint32_t low,high,ten=asked*10U;
 l->asked=asked;
 if(!asked||!l->sliderKnown)return;
 leo_auto_ends(l->slider,&low,&high);
 if(ten+30U>=high&&ten<=high+30U)l->on=1;
 else if(asked+1U>=l->slider&&asked<=l->slider+1U)l->on=0;
}
static void leo_auto_wake(LeoAutoLight *l){l->quick=4;l->side=0;l->count=0;}
/* From which level on the lamp leaves its step k: half a step and a fifth more. */
static int leo_auto_side(uint32_t step,uint32_t level)
{
 static const uint16_t up[9]={1,37,93,174,280,411,568,750,957},down[10]={0,0,21,66,137,233,355,501,673,870};
 if(step<9U&&level>=up[step])return 1;
 return level<down[step>9U?9U:step]?-1:0;
}
/* One reading; `step` maps a level to 0..9. Returns when the next one is wanted. */
static uint32_t leo_auto_sample(LeoAutoLight *l,uint32_t raw,uint32_t nowMS,uint32_t (*step)(uint32_t))
{
 uint32_t quick=l->quick;int side;
 if(!l->known){l->ambient=leo_auto_ambient(raw);l->known=1;l->side=0;return LEO_AUTO_REST_MS;}
 if(!l->on){l->ambient=leo_auto_ambient(raw);l->side=0;return LEO_AUTO_OFF_MS;}
 if(!l->asked){l->side=0;return LEO_AUTO_REST_MS;}
 if(quick)--l->quick;
 side=leo_auto_side(step(leo_auto_output(l)),leo_auto_level(l,leo_auto_ambient(raw)));
 if(!side){l->side=0;return quick?LEO_AUTO_UP_MS:LEO_AUTO_REST_MS;}
 if(side!=l->side){l->side=side;l->count=0;l->since=nowMS;l->best=raw;}
 ++l->count;
 /* of all readings since then the one nearest to the present light */
 if(side>0?raw<l->best:raw>l->best)l->best=raw;
 if(side>0?l->count>=2U:quick?l->count>=2U:(l->count>=4U&&nowMS-l->since>=(uint32_t)LEO_AUTO_DARK_MS)){
  l->ambient=leo_auto_ambient(l->best);l->side=0;
  if(side>0)++l->brighter;else ++l->darker;
  return LEO_AUTO_UP_MS;
 }
 return side>0||quick?LEO_AUTO_UP_MS:LEO_AUTO_DOWN_MS;
}
/* The sensor gives nothing any more: never stay dark because of an old value. */
static void leo_auto_lost(LeoAutoLight *l)
{l->side=0;if(l->known&&l->ambient<(uint32_t)LEO_AUTO_ROOM)l->ambient=LEO_AUTO_ROOM;}
/* A level in the middle of a lamp step, for the steps on the way. */
static uint32_t leo_auto_middle(uint32_t step)
{
 static const uint16_t middle[10]={0,13,51,114,202,316,455,619,809,1024};
 return middle[step>9U?9U:step];
}
#endif