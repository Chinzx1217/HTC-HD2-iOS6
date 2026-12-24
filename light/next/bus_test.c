/* PC test: the real leo_touch_transport.c against a model of the QSD8250 I2C controller and of a slave at 0x66.
 * It proves what is written into the controller, in which order, and how errors end.
 * The slave is an ASSUMPTION (busy for a while after a STOP); it does not prove what the real microP does. */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "leo_touch_transport.c"
#define CHECK(x) do{if(!(x)){printf("FAILED line %d: %s\n",__LINE__,#x);exit(1);}}while(0)

static uint64_t T=1000000000ULL;
static uint32_t wrote[64];static unsigned count;
static struct{int active,reading,failed,nack,want_stop;uint32_t have;unsigned left;uint8_t command;uint64_t busy_until;} bus;
static uint64_t busy_ns;static int dead,line_low;static uint8_t reply[3];
static unsigned at;
static uint32_t status(void)
{uint32_t s=0;if(bus.active)s|=0x300;if(bus.failed)s|=0xc8;if(bus.reading&&bus.active&&!bus.failed)s|=2;return s;}
static uint32_t rd_reg(void *c,uint32_t region,uint32_t off)
{
 (void)c;T+=1000;
 if(region==LEO_TOUCH_GPIO1&&off==0x858)return line_low?0:1u<<24; /* GPIO92, touch line */
 if(region!=LEO_TOUCH_I2C)return 0;
 if(off==0x08)return status();
 if(off==0x10)return 0x100;
 if(off==0x0c){uint8_t v=reply[at++];CHECK(bus.reading&&at<=3);if(bus.want_stop){if(bus.want_stop==1){bus.want_stop=2;}else{bus.active=bus.reading=0;bus.want_stop=0;}}return v;}
 return 0;
}
static void wr_reg(void *c,uint32_t region,uint32_t off,uint32_t v)
{
 (void)c;T+=1000;if(region!=LEO_TOUCH_I2C||off!=0)return;
 CHECK(count<64);wrote[count++]=v;
 if(v==(0x300|0xcc)){bus.active=bus.reading=bus.failed=0;return;}            /* address and STOP: cleaning up */
 if(v&0x100){
  CHECK((v&0xfe)==0xcc);bus.active=1;bus.failed=0;bus.reading=v&1;at=0;
  if(dead||T<bus.busy_until){bus.failed=1;bus.reading=0;}
  return;
 }
 if(bus.reading){CHECK(v==0x200);bus.want_stop=1;return;}                     /* STOP after the next byte */
 bus.command=(uint8_t)v;T+=90000;
 if(v&0x200){bus.active=0;bus.busy_until=T+busy_ns;}                          /* STOP: the slave goes to work */
}
static uint64_t now(void *c){(void)c;return T;}
static int wait_us(void *c,uint32_t us){(void)c;T+=us*1000ULL;return 1;}
static LeoTouchState s;
static void fresh(void)
{
 LeoTouchIO io={0,rd_reg,wr_reg,now,wait_us,4096,0};
 memset(&s,0,sizeof(s));memset(&bus,0,sizeof(bus));s.io=io;s.ready=1;count=0;T+=100000000;dead=line_low=0;busy_ns=0;
}
int main(void)
{
 uint8_t b[3];
 reply[0]=1;reply[1]=0x2c;reply[2]=0x77;
 fresh();memset(b,0xee,3);CHECK(leo_touch_sensor_read(&s,0x33,b,2,0)==0&&b[0]==1&&b[1]==0x2c&&b[2]==0xee);
 CHECK(count==4&&wrote[0]==0x1cc&&wrote[1]==0x033&&wrote[2]==0x1cd&&wrote[3]==0x200);CHECK(!bus.active);
 puts("way 0, 2 bytes: START W, command without STOP, repeated START R, one STOP: the words i2c-msm.c writes OK");
 fresh();CHECK(leo_touch_sensor_read(&s,0x83,b,3,0)==0&&b[1]==0x2c&&b[2]==0x77&&count==4&&wrote[1]==0x083&&!bus.active);puts("way 0, 3 bytes OK");
 fresh();CHECK(leo_touch_sensor_read(&s,0x33,b,2,1)==0&&count==4&&wrote[1]==0x233);puts("way 1: the old shape, STOP after the command OK");

 fresh();busy_ns=1000000;memset(b,0xee,3);CHECK(leo_touch_sensor_read(&s,0x33,b,2,1)==LEO_TOUCH_BUS_ERROR&&b[0]==0xee&&s.ready&&!bus.active&&s.last_diagnostic>>24==4);
 printf("a slave busy 1 ms after a STOP: way 1 fails, bus=%08x, bus free again, data untouched OK\n",(unsigned)s.last_diagnostic);
 CHECK((s.last_diagnostic&0xffff)==0x03c8);
 T+=20000000;CHECK(leo_touch_sensor_read(&s,0x33,b,2,0)==0);T+=20000000;CHECK(leo_touch_sensor_read(&s,0x33,b,2,2)==0);puts("the same slave: way 0 and way 2 read OK");

 fresh();dead=1;CHECK(leo_touch_sensor_read(&s,0x33,b,2,0)==LEO_TOUCH_BUS_ERROR&&s.ready&&!bus.active&&s.last_diagnostic>>24==2);puts("nobody at the address: error at the command, bus free again OK");
 fresh();CHECK(leo_touch_sensor_read(&s,0x33,b,3,0)==LEO_TOUCH_ARGUMENT&&leo_touch_sensor_read(&s,0x22,b,2,0)==LEO_TOUCH_ARGUMENT&&leo_touch_sensor_read(&s,0x33,b,2,3)==LEO_TOUCH_ARGUMENT&&!count);
 fresh();line_low=1;CHECK(leo_touch_sensor_read(&s,0x33,b,2,0)==LEO_TOUCH_NOT_READY&&!count&&leo_touch_sensor_read(&s,0x83,b,3,0)==0);puts("touch line low: light waits, proximity reads OK");
 fresh();CHECK(leo_touch_sensor_read(&s,0x33,b,2,0)==0&&leo_touch_sensor_read(&s,0x33,b,2,0)==LEO_TOUCH_NOT_READY);puts("never closer than 1.5 ms OK");
 fresh();CHECK(leo_touch_sensor_power(&s,2,1)==0&&count==4&&wrote[0]==0x1cc&&wrote[1]==0x090&&wrote[2]==0x000&&wrote[3]==0x202);puts("supply on: 90 00 02 as Linux OK");
 puts("BUS TESTS OK");return 0;
}
