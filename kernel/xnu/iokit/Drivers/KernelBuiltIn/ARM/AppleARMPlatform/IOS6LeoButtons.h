#ifndef IOS6_LEO_BUTTONS_H
#define IOS6_LEO_BUTTONS_H
#include <stdint.h>
/* GPIO facts: pinned HTC Leo Linux board-keypad/header + QSD8X50 gpio_hw.
 * Only33,32,31 outputs and42,41,40/94 inputs change direction. GPIO16/22/109
 * charger controls are never addressed; all unrelated bits survive RMW.
 * Pinmux/pull-up configuration is inherited from the working MAGLDR keypad. */
struct LeoButtonsIO {void *cookie;uint32_t (*read)(void *,uint32_t,uint32_t);
 void (*write)(void *,uint32_t,uint32_t,uint32_t);int (*delay_us)(void *,uint32_t);int (*mapped)(void *);};
struct LeoButtonsState {LeoButtonsIO io;uint32_t stable,candidate,ready,rawMatrix,matrixPower,directPower;
 uint64_t since[7],lastSample;uint32_t errors;};
static void leo_buttons_rmw(LeoButtonsState *s,uint32_t region,uint32_t off,uint32_t mask,uint32_t value)
{uint32_t old=s->io.read(s->io.cookie,region,off);s->io.write(s->io.cookie,region,off,(old&~mask)|(value&mask));}
static int leo_buttons_init(LeoButtonsState *s,const LeoButtonsIO *io)
{
 if(!s||!io||!io->read||!io->write||!io->delay_us||!io->mapped||!io->mapped(io->cookie))return 0;
 LeoButtonsState zero={};*s=zero;s->io=*io;
 leo_buttons_rmw(s,3,0xc00,0x38000U,0x38000U);
 leo_buttons_rmw(s,3,0xc08,0x7038000U,0x38000U);
 leo_buttons_rmw(s,2,0x828,1U<<26,0);
 /* Polling owns these inputs: suppress only their unhandled APPS IRQs. */
 leo_buttons_rmw(s,3,0xc60,0x07000000U,0);
 leo_buttons_rmw(s,2,0x8b8,1U<<26,0);
 if((s->io.read(s->io.cookie,3,0xc00)&0x38000U)!=0x38000U||
    (s->io.read(s->io.cookie,3,0xc08)&0x7038000U)!=0x38000U||
    (s->io.read(s->io.cookie,2,0x828)&(1U<<26)))return 0;
 s->ready=1;return 1;
}
static int leo_buttons_poll(LeoButtonsState *s,uint64_t now,uint32_t *mask)
{
 if(!s||!mask||!s->ready||!s->io.mapped(s->io.cookie)||now<s->lastSample)return 0;
 uint32_t raw=0;static const unsigned pins[3]={33,32,31};
 for(unsigned col=0;col<3;col++){
  leo_buttons_rmw(s,3,0xc00,0x38000U,0x38000U&~(1U<<(pins[col]-16U)));
  int settled=s->io.delay_us(s->io.cookie,40);uint32_t in=s->io.read(s->io.cookie,3,0xc20);
  if(!settled){leo_buttons_rmw(s,3,0xc00,0x38000U,0x38000U);++s->errors;return 0;}
  for(unsigned row=0;row<3;row++)if(!(in&(1U<<(26U-row))))raw|=1U<<(col*3U+row);
 }
 leo_buttons_rmw(s,3,0xc00,0x38000U,0x38000U);s->rawMatrix=raw;
 /* Ambiguous matrix contacts freeze matrix debounce; independent GPIO94
  * still produces both edges, including when ignored keys form a rectangle. */
 bool ghost=false;
 for(unsigned a=0;a<3;a++)for(unsigned b=a+1;b<3;b++){
  uint32_t shared=((raw>>(a*3))&(raw>>(b*3)))&7U;
  if(shared&&(shared&(shared-1U)))ghost=true;
 }
 if(ghost)++s->errors;
 uint32_t power=s->io.read(s->io.cookie,2,0x858);
 uint32_t observed=((raw&(1U<<7))?1U:0U)|((raw&(1U<<5))?2U:0U)|((raw&1U)?4U:0U)|((raw&2U)?8U:0U)|((!(power&(1U<<26)))?16U:0U)|
  ((raw&(1U<<4))?32U:0U)| /* green call key: column GPIO32, row GPIO41 */
  ((raw&(1U<<6))?64U:0U); /* back key: column GPIO31, row GPIO42 */
 for(unsigned i=0;i<7;i++){
  uint32_t bit=1U<<i;
  if(ghost && i!=4){s->since[i]=now;continue;}
  if((observed^s->candidate)&bit){s->candidate=(s->candidate&~bit)|(observed&bit);s->since[i]=now;}
  if(now-s->since[i]>=5000000ULL){
   if(i==1)s->matrixPower=(s->candidate&bit)?1U:0U;
   else if(i==4)s->directPower=(s->candidate&bit)?1U:0U;
   else s->stable=(s->stable&~bit)|(s->candidate&bit);
  }
 }
 s->stable=(s->stable&~2U)|((s->matrixPower||s->directPower)?2U:0U);
 s->lastSample=now;*mask=s->stable;return 1;
}
#endif
