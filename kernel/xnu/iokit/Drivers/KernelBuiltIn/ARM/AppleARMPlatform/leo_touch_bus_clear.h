#ifndef LEO_TOUCH_BUS_CLEAR_H
#define LEO_TOUCH_BUS_CLEAR_H
#include "IOS7LeoTouchTransport.h"
/* Linux htcleo52a4109e: devices.c msm_set_i2c_mux and i2c-msm.c
 * msm_i2c_recover_bus_busy. GPIO95=SCL,96=SDA; QSD GPIO bank4.
 * Caller holds the SAME touch/aux I2C lock. No data byte, panel reset,
 * charger command, arbitrary target or unbounded retry is issued here. */
typedef struct {
 void *cookie;
 uint32_t (*read)(void *,uint32_t,uint32_t);
 void (*write)(void *,uint32_t,uint32_t,uint32_t);
 int (*delay_us)(void *,uint32_t);
 int (*mux)(void *,uint32_t pin,uint32_t function,uint32_t output,uint32_t drive);
} LeoTouchBusClearIO;
static inline void leo_touch_bus_bits(const LeoTouchBusClearIO *io,uint32_t off,uint32_t mask,uint32_t bits)
{uint32_t v=io->read(io->cookie,LEO_TOUCH_GPIO1,off);io->write(io->cookie,LEO_TOUCH_GPIO1,off,(v&~mask)|(bits&mask));}
static inline int leo_touch_bus_clear(const LeoTouchBusClearIO *io)
{
 if(!io||!io->read||!io->write||!io->delay_us||!io->mux)return LEO_TOUCH_ARGUMENT;
 if(!(io->read(io->cookie,LEO_TOUCH_I2C,8)&0x101U))return LEO_TOUCH_OK;
 uint32_t out=io->read(io->cookie,LEO_TOUCH_GPIO1,0x80c),oe=io->read(io->cookie,LEO_TOUCH_GPIO1,0x82c);
 int result=LEO_TOUCH_OK,restore=0,clockHigh=0;uint32_t lines=0;
 /* Preload LOW; release means input, never a driven HIGH. */
 leo_touch_bus_bits(io,0x80c,3U,0);leo_touch_bus_bits(io,0x82c,3U,0);
 if(io->mux(io->cookie,95,0,1,0))result=LEO_TOUCH_GPIO_ERROR;
 if(!result&&io->mux(io->cookie,96,0,1,0))result=LEO_TOUCH_GPIO_ERROR;
 if(!result){
  for(unsigned n=0;n<9U;++n){
   lines=io->read(io->cookie,LEO_TOUCH_GPIO1,0x85c);
   if((lines&2U)&&clockHigh)break;
   leo_touch_bus_bits(io,0x82c,1U,1U);if(!io->delay_us(io->cookie,5)){result=LEO_TOUCH_CLOCK_ERROR;break;}
   leo_touch_bus_bits(io,0x82c,2U,2U);if(!io->delay_us(io->cookie,5)){result=LEO_TOUCH_CLOCK_ERROR;break;}
   leo_touch_bus_bits(io,0x82c,1U,0);if(!io->delay_us(io->cookie,5)){result=LEO_TOUCH_CLOCK_ERROR;break;}
   if(!(io->read(io->cookie,LEO_TOUCH_GPIO1,0x85c)&1U)&&!io->delay_us(io->cookie,20)){result=LEO_TOUCH_CLOCK_ERROR;break;}
   if(!(io->read(io->cookie,LEO_TOUCH_GPIO1,0x85c)&1U)&&!io->delay_us(io->cookie,10000)){result=LEO_TOUCH_CLOCK_ERROR;break;}
   clockHigh=(io->read(io->cookie,LEO_TOUCH_GPIO1,0x85c)&1U)!=0;
   leo_touch_bus_bits(io,0x82c,2U,0);if(!io->delay_us(io->cookie,5)){result=LEO_TOUCH_CLOCK_ERROR;break;}
  }
  lines=io->read(io->cookie,LEO_TOUCH_GPIO1,0x85c);
  if(!result&&(lines&3U)!=3U)result=LEO_TOUCH_TIMEOUT;
 }
 /* Both restores attempted even after the first mux failed. Input8mA is
  * board-htcleo.c clock_strength/data_strength, not a guessed setting. */
 leo_touch_bus_bits(io,0x82c,3U,0);
 if(io->mux(io->cookie,95,1,0,3))restore=1;
 if(io->mux(io->cookie,96,1,0,3))restore=1;
 if(restore)return LEO_TOUCH_GPIO_ERROR; /* inputs left released; fail closed */
 leo_touch_bus_bits(io,0x80c,3U,out);leo_touch_bus_bits(io,0x82c,3U,oe);
 if(!io->delay_us(io->cookie,10)&&!result)result=LEO_TOUCH_CLOCK_ERROR;
 if(!result&&(io->read(io->cookie,LEO_TOUCH_I2C,8)&0x101U))result=LEO_TOUCH_TIMEOUT;
 return result;
}
#endif
