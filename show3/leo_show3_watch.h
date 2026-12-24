/* Panel counters and the "is this output still being read" book, part of pe_qsd8250_leo.c. Everything here rests until
 * the boot argument leo_show3=1 got its memory (leo_watch).
 * Status register 0x24, cleared by writing 0x28, MDP 3.1: bit 14 DMA_P done, bit 15 LCDC frame start, bit 16 LCDC underflow. */
#define LEO_DONE_BIT  (1U<<14)
#define LEO_START_BIT (1U<<15)
#define LEO_UNDER_BIT (1U<<16)
enum { WATCH_1MS, WATCH_3MS, WATCH_8MS, WATCH_17MS, WATCH_LONGER,     /* kick to its first done, as seen by the poll */
       WATCH_DONE_FIRST, WATCH_START_FIRST, WATCH_ONE_POLL,           /* which came first after the kick; both in one look */
       WATCH_STARTS, WATCH_UNDER, WATCH_UNDER_BETWEEN,                /* underflow while a picture is awaited; since the one before */
       WATCH_SECOND, WATCH_OUT_WAITS, WATCH_OUT_LONGEST, WATCH_END };
static volatile int leo_watch;
static uint32_t leo_watch_n[WATCH_END];
static uint64_t leo_watch_kick;
static uint64_t leo_watch_look,leo_watch_look_before;                  /* when the status was looked at last */
static int leo_watch_read;                                             /* a refresh began after the first done: the panel reads the new picture */
static int leo_watch_started;                                          /* 0 no frame start since the kick, 1 in an earlier look, 2 in this one */
/* An output that was replaced is free after two dones: the first may still belong to the refresh that was reading it. */
static uint32_t leo_out_need[3];
static int leo_out_front=-1;

static uint32_t leo_watch_us(uint64_t since)
{
 uint64_t ns=0;(absolutetime_to_nanoseconds)(mach_absolute_time()-since,&ns);
 return ns>4000000000ULL?4000000U:(uint32_t)ns/1000U;
}
/* The three below: interrupts masked by the caller. */
static void leo_watch_status(uint32_t status,int showing)
{
 if(!leo_watch)return;
 if(status&(LEO_START_BIT|LEO_UNDER_BIT)){leo_write(0x28,status&(LEO_START_BIT|LEO_UNDER_BIT));leo_sync();}
 if(status&LEO_UNDER_BIT)++leo_watch_n[showing?WATCH_UNDER:WATCH_UNDER_BETWEEN];
 if(leo_watch_started==2)leo_watch_started=1;
 if(!showing&&(status&LEO_START_BIT))leo_watch_read=1;
 if(status&LEO_START_BIT){++leo_watch_n[WATCH_STARTS];if(!leo_watch_started)leo_watch_started=2;}
 leo_watch_look_before=leo_watch_look;leo_watch_look=mach_absolute_time();
}
static void leo_watch_done(int first)
{
 if(!leo_watch)return;
 for(unsigned i=0;i<3;i++)if(leo_out_need[i])--leo_out_need[i];
 if(!first){++leo_watch_n[WATCH_SECOND];return;}
 /* both since a look a moment ago: done, then the start behind it. The other way round they are nearly a refresh apart. */
 if(leo_watch_started==2&&leo_watch_us(leo_watch_look_before)<8000U)leo_watch_read=1;
 uint32_t us=leo_watch_us(leo_watch_kick);
 ++leo_watch_n[us<=1000U?WATCH_1MS:us<=3000U?WATCH_3MS:us<=8000U?WATCH_8MS:us<=17000U?WATCH_17MS:WATCH_LONGER];
 ++leo_watch_n[leo_watch_started==2?WATCH_ONE_POLL:leo_watch_started?WATCH_START_FIRST:WATCH_DONE_FIRST];
}
/* Directly after the kick. output: 0..2, or -1 for the old framebuffer */
static void leo_watch_kicked(int output)
{
 if(!leo_watch)return;
 leo_watch_status(leo_read(0x24),0);                                   /* what was left over from before */
 leo_watch_started=leo_watch_read=0;leo_watch_kick=mach_absolute_time();
 if(output==leo_out_front)return;
 if(leo_out_front>=0)leo_out_need[leo_out_front]=2;
 leo_out_front=output;if(output>=0)leo_out_need[output]=0;
}
