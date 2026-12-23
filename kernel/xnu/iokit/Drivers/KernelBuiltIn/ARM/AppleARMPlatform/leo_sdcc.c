/* Owned QSD8250 Leo PIO PAL; ordinary media remains read-only. Numeric facts crosschecked
 * against local HTC Linux SDCC/WinCE clock and read-only Leo EKA2 BSP sources.
 * Private CMD24 is only for the validated owned-log capability. No Linux/EKA2
 * ABI, DMA, IRQ callback or private VA reused. */
#include "leo_sdcc.h"
#include "IOS7LabSDProtocol.h"
#define BIT(n) (1U<<(n))
#define STATUS 0x34U
#define CLEAR 0x38U
#define CMDERR (BIT(0)|BIT(2))
#define DATAERR (BIT(1)|BIT(3)|BIT(4)|BIT(5))
#define R1ERR 0xfdffe008U
#define SECOND 1000000000ULL
static uint32_t rd(struct leo_sd_card *c,unsigned r,unsigned o)
{ return c->io.read(c->io.cookie,r,o); }
static void wr(struct leo_sd_card *c,unsigned r,unsigned o,uint32_t v)
{ c->io.write(c->io.cookie,r,o,v); }
static int delay(struct leo_sd_card *c,uint32_t us)
{ return c->io.delay_us(c->io.cookie,us)?LEO_SD_OK:LEO_SD_CLOCK; }
static int expired(struct leo_sd_card *c,uint64_t start,uint64_t limit,uint32_t n)
{ return n>=c->io.poll_bound || c->io.now_ns(c->io.cookie)-start>=limit; }
#define FIFO 0x80U
#define DATAEND BIT(8)
#define RXHALF BIT(15)
#define RXAVAIL BIT(21)
#define RXFULL BIT(17)
/* MCI_CLK as programmed since the first hardware boot: enable, flow control,
 * feedback clock; WIDEBUS field (bits 11:10) 0 = one data line. */
#define CLK_ONEBIT (BIT(8)|BIT(12)|BIT(15))
#define CLK_WIDE4 BIT(11) /* WIDEBUS = 2: DAT0..3 (Linux msm_sdcc set_ios) */
static int leave_wide(struct leo_sd_card *c,int error,uint8_t scratch[512]);
static int regwrite(struct leo_sd_card *c,unsigned off,uint32_t value)
{ wr(c,LEO_SDCC,off,value);return delay(c,50U); }
void leo_sd_init(struct leo_sd_card *c,const struct leo_sd_io *io)
{
 unsigned i;uint8_t *p=(uint8_t *)c;
 for(i=0;i<sizeof(*c);++i)p[i]=0;
 c->io=*io;
 c->command=c->status=c->rpc_status=UINT32_MAX;
 c->last_rpc_command=c->last_rpc_arg1=c->last_rpc_arg2=UINT32_MAX;
 c->bus_width=1U;c->wide_result=LEO_SD_WIDE_NOT_TRIED;
}
int leo_sd_rpc(struct leo_sd_card *c,uint32_t cmd,uint32_t *a,uint32_t *b)
{
 uint64_t begin;uint32_t n=0,status;
 if(!a||!b||!cmd)return LEO_SD_ARGUMENT;
 c->last_rpc_command=cmd;c->last_rpc_arg1=*a;c->last_rpc_arg2=*b;
 c->rpc_status=UINT32_MAX; /* A previous reply does not belong to this attempt. */
 if(c->rpc_uncertain)return LEO_SD_RPC_UNCERTAIN;
 if(c->io.rpc){
  int r=c->io.rpc(c->io.cookie,cmd,a,b,&c->rpc_status);
  if(r==LEO_SD_RPC_UNCERTAIN)c->rpc_uncertain=1;return r;
 }
 /* Shared mailbox ownership is not stolen from another firmware client. */
 if(rd(c,LEO_PROC,0)!=0)return LEO_SD_RPC_BUSY;
 begin=c->io.now_ns(c->io.cookie);
 while(rd(c,LEO_PROC,0x14)!=1U) {
  if(expired(c,begin,SECOND,++n))return LEO_SD_TIMEOUT;
 }
 if(rd(c,LEO_PROC,0)!=0)return LEO_SD_RPC_BUSY;
 wr(c,LEO_PROC,0,cmd);wr(c,LEO_PROC,8,*a);wr(c,LEO_PROC,12,*b);
 /* Native write callback performs DSB; doorbell is sent after mailbox stores. */
 wr(c,LEO_CSR,0x418,1U);begin=c->io.now_ns(c->io.cookie);n=0;
 while(rd(c,LEO_PROC,0)!=1U) {
  if(expired(c,begin,SECOND,++n)) {
   c->rpc_uncertain=1;return LEO_SD_RPC_UNCERTAIN;
  }
 }
 status=rd(c,LEO_PROC,4);c->rpc_status=status;
 if(status==3U){*a=rd(c,LEO_PROC,8);*b=rd(c,LEO_PROC,12);}
 /* DONE owns a completed reply even on failure: restore IDLE on both paths. */
 wr(c,LEO_PROC,0,0U);
 return status==3U?LEO_SD_OK:LEO_SD_RPC_FAILED;
}
static int rpc_values(struct leo_sd_card *c,uint32_t cmd,uint32_t a,uint32_t b)
{ return leo_sd_rpc(c,cmd,&a,&b); }
static int power_clock(struct leo_sd_card *c)
{
 unsigned pin;int r;uint32_t value;
 c->stage=1;
 r=rpc_values(c,30U,23U,1U);if(r)return r; /* GP6 enable */
 for(pin=62U;pin<=67U;++pin) {
  value=(pin<<4)|1U|BIT(14)|((pin==62U?0U:3U)<<15)|((pin<=63U?3U:1U)<<17);
  r=rpc_values(c,37U,value,0U);if(r)return r;
 }
 r=rpc_values(c,31U,23U,2850U);if(r)return r;
 c->stage=2;
 r=rpc_values(c,50U,16U,0U);if(r)return r; /* SDCC2 PCLK */
 r=rpc_values(c,58U,67U,1U);if(r)return r; /* Leo firmware 144kHz selector */
 r=rpc_values(c,50U,67U,0U);if(r)return r;
 c->requested_clock_hz=144000U;c->requested_selector=1U;
 if(c->io.clock_mask)c->io.clock_mask(c->io.cookie,BIT(8),BIT(8));
 else{value=rd(c,LEO_CLOCK,0);wr(c,LEO_CLOCK,0,value|BIT(8));}
 if(!(rd(c,LEO_CLOCK,0)&BIT(8)))return LEO_SD_CLOCK;
 r=regwrite(c,0x3c,0);if(r)return r;
 r=regwrite(c,0x40,0);if(r)return r;
 /* Own no inherited transfer. Stop both state machines with the actual
  * post-write delay, then reject retained activity/FIFO instead of flushing. */
 r=regwrite(c,0x0c,0);if(r)return r;
 r=regwrite(c,0x2c,0);if(r)return r;
 value=rd(c,LEO_SDCC,STATUS);c->status=value;
 if(value&(BIT(11)|BIT(12)|BIT(13)|BIT(21)))return LEO_SD_DATA;
 r=regwrite(c,CLEAR,0x07c007ffU);if(r)return r;
 r=regwrite(c,4,CLK_ONEBIT);if(r)return r; /* One-bit */
 c->bus_width=1U;c->burst=0;
 r=regwrite(c,0,2);if(r)return r;
 r=delay(c,1000);if(r)return r;
 r=regwrite(c,0,3);if(r)return r;
 return delay(c,1000);
}
/* response:0 none,1 R1/R6/R7,2 R2,3 R3; busy only for R1b. */
static int command(struct leo_sd_card *c,uint32_t cmd,uint32_t arg,
                   unsigned response,int busy,int data,uint32_t out[4])
{
 uint32_t flags=cmd|BIT(10),status,n=0;uint64_t begin;unsigned i;int r;
 c->command=cmd;
 r=regwrite(c,0x0c,0);if(r)return r;
 r=regwrite(c,CLEAR,CMDERR|BIT(6)|BIT(7)|BIT(23));if(r)return r;
 if(response)flags|=BIT(6);
 if(response==2U)flags|=BIT(7);
 if(busy)flags|=BIT(11);
 if(data)flags|=BIT(12);
 wr(c,LEO_SDCC,8,arg);wr(c,LEO_SDCC,0x0c,flags);
 begin=c->io.now_ns(c->io.cookie);
 for(;;) {
  status=rd(c,LEO_SDCC,STATUS);c->status=status;
  if(status&BIT(2))return LEO_SD_TIMEOUT;
  if((status&BIT(0))&&response!=3U)return LEO_SD_COMMAND;
  if(status&(response?(BIT(6)|(response==3U?BIT(0):0U)):BIT(7)))break;
  if(expired(c,begin,SECOND,++n))return LEO_SD_TIMEOUT;
 }
 if(out&&response)for(i=0;i<4U;++i)out[i]=rd(c,LEO_SDCC,0x14U+4U*i);
 if(busy) {
  begin=c->io.now_ns(c->io.cookie);n=0;
  for(;;) {
   status=rd(c,LEO_SDCC,STATUS);c->status=status;
   if(status&BIT(2))return LEO_SD_TIMEOUT;
   if(status&(BIT(0)|DATAERR))return LEO_SD_COMMAND;
   if(status&BIT(23))break;
   if(expired(c,begin,SECOND,++n))return LEO_SD_TIMEOUT;
  }
 }
 return LEO_SD_OK;
}
static int ready(struct leo_sd_card *c)
{
 uint32_t resp[4];unsigned attempt;int r;
 for(attempt=0;attempt<100U;++attempt) {
  r=command(c,13U,c->rca,1U,0,0,resp);if(r)return r;
  if(resp[0]&R1ERR)return LEO_SD_PROTOCOL;
  if((resp[0]&BIT(8))&&((resp[0]>>9)&15U)==4U)return LEO_SD_OK;
  r=delay(c,1000);if(r)return r;
 }
 return LEO_SD_TIMEOUT;
}
int leo_sd_start(struct leo_sd_card *c)
{
 uint32_t resp[4];unsigned i,attempt;int r,v2,protected_media=0,done=0;
 if(!c||!c->io.read||!c->io.write||!c->io.now_ns||!c->io.delay_us||!c->io.poll_bound)return LEO_SD_ARGUMENT;
 if(c->faulted)return LEO_SD_FAULTED;
 r=power_clock(c);if(r)goto fail;
 c->stage=3;
 r=command(c,0,0,0,0,0,0);if(r)goto fail;
 r=command(c,8,0x1aaU,1,0,0,resp);v2=r==LEO_SD_OK;
 if(v2&&resp[0]!=0x1aaU){r=LEO_SD_PROTOCOL;goto fail;}
 if(!v2&&r!=LEO_SD_TIMEOUT)goto fail; /* Only expected SDv1 no-response */
 for(attempt=0;attempt<100U;++attempt) {
  r=command(c,55,0,1,0,0,resp);if(r)goto fail;
  if((resp[0]&R1ERR)||!(resp[0]&BIT(5))){r=LEO_SD_PROTOCOL;goto fail;}
  r=command(c,41,0x00010000U|(v2?BIT(30):0U),3,0,0,resp);if(r)goto fail;
  if(resp[0]&BIT(31)) {done=1;c->ocr=resp[0];c->high_capacity=!!(resp[0]&BIT(30));break;}
  r=delay(c,10000);if(r)goto fail;
 }
 if(!done){r=LEO_SD_TIMEOUT;goto fail;}
 if(!(c->ocr&0x00010000U)||(!v2&&c->high_capacity)){r=LEO_SD_PROTOCOL;goto fail;}
 c->stage=4;
 r=command(c,2,0,2,0,0,resp);if(r)goto fail;
 for(i=0;i<4U;++i)c->cid[i]=resp[i];
 r=command(c,3,0,1,0,0,resp);if(r)goto fail;
 if((resp[0]&0xe000U)||!(resp[0]&0xffff0000U)){r=LEO_SD_PROTOCOL;goto fail;}
 c->rca=resp[0]&0xffff0000U;
 r=command(c,9,c->rca,2,0,0,resp);if(r)goto fail;
 for(i=0;i<4U;++i)c->csd[i]=resp[i];
 if(!ios7lab_sd_capacity(c->csd,c->high_capacity,&c->sectors,&protected_media)){r=LEO_SD_PROTOCOL;goto fail;}
 c->csd_write_protected=protected_media;
 c->stage=5;
 r=command(c,7,c->rca,1,1,0,resp);if(r)goto fail;
 if(resp[0]&R1ERR){r=LEO_SD_PROTOCOL;goto fail;}
 if(!c->high_capacity){r=command(c,16,512,1,0,0,resp);if(r)goto fail;if(resp[0]&R1ERR){r=LEO_SD_PROTOCOL;goto fail;}}
 r=ready(c);if(r)goto fail;
 c->initialized=1;return LEO_SD_OK;
fail:
 c->faulted=1;return r;
}
/* Single-block read without latching a fault; leo_sd_read_sector latches. */
static int read_single(struct leo_sd_card *c,uint64_t sector,uint8_t bytes[512])
{
 uint32_t arg,resp[4],status,word,n=0,words=0;uint64_t begin;unsigned i;int r;
 if(!c||!bytes||sector>=c->sectors||!ios7lab_sd_command_address(sector,c->high_capacity,&arg))return LEO_SD_ARGUMENT;
 if(!c->initialized||c->faulted)return LEO_SD_FAULTED;
 c->stage=6;
 r=regwrite(c,0x2c,0);if(r)return r;
 status=rd(c,LEO_SDCC,STATUS);c->status=status;
 /* W1C flags do not drain a FIFO. Never consume inherited/stale data. */
 if(status&(BIT(21)|BIT(12)|BIT(13)))return LEO_SD_DATA;
 r=regwrite(c,CLEAR,0x07c007ffU);if(r)return r;
 r=regwrite(c,0x24,0xffffffffU);if(r)return r;
 r=regwrite(c,0x28,512U);if(r)return r;
 r=regwrite(c,0x2c,(512U<<4)|BIT(0)|BIT(1)|BIT(20));if(r)return r;
 r=command(c,17,arg,1,0,1,resp);if(r)goto stop;
 if(resp[0]&R1ERR){r=LEO_SD_PROTOCOL;goto stop;}
 begin=c->io.now_ns(c->io.cookie);
 for(;;) {
  status=rd(c,LEO_SDCC,STATUS);c->status=status;
  if(status&DATAERR){r=status&BIT(3)?LEO_SD_TIMEOUT:LEO_SD_DATA;break;}
  if(status&BIT(21)) {
   if(words==128U){r=LEO_SD_DATA;break;}
   word=rd(c,LEO_SDCC,0x80);for(i=0;i<4U;++i)bytes[words*4U+i]=(uint8_t)(word>>(8U*i));++words;
  }
  if((status&BIT(8))&&!(status&BIT(21))) {
   r=(words==128U&&rd(c,LEO_SDCC,0x30)==0U)?LEO_SD_OK:LEO_SD_SHORT;break;
  }
  if(expired(c,begin,2ULL*SECOND,++n)){r=LEO_SD_TIMEOUT;break;}
 }
stop:
 {int stopped=regwrite(c,0x2c,0);if(r==LEO_SD_OK)r=stopped;}
 if(r==LEO_SD_OK&&sector==0U&&c->requested_clock_hz==144000U)c->slow_read0_ok=1;
 return r;
}
int leo_sd_read_sector(struct leo_sd_card *c,uint64_t sector,uint8_t bytes[512])
{
 int r=read_single(c,sector,bytes);
 /* 4-bit mode only: leave it (full restart, 1-bit) and repeat the read once
  * before the failure is treated as it always was. bytes is the scratch. */
 if(r!=LEO_SD_OK&&r!=LEO_SD_ARGUMENT&&r!=LEO_SD_FAULTED&&c->bus_width==4U){
  r=leave_wide(c,r,bytes);if(r)return r;
  r=read_single(c,sector,bytes);
 }
 if(r!=LEO_SD_OK&&r!=LEO_SD_ARGUMENT&&r!=LEO_SD_FAULTED)c->faulted=1;
 return r;
}
/* Discard FIFO words left by an aborted transfer (FIFO holds 16 words). */
static void drain_fifo(struct leo_sd_card *c)
{
 unsigned n;
 for(n=0;n<64U&&(rd(c,LEO_SDCC,STATUS)&RXAVAIL);++n)(void)rd(c,LEO_SDCC,FIFO);
}
/* CMD12 after a read: R1b response without PROG_ENA, as cLK msm_shared and
 * HtcLeoPkg issue it. A card that read ahead past the last card sector may
 * flag OUT_OF_RANGE here; the requested data was already complete, so the R1
 * error bits are not treated as a transfer failure. */
static int stop_transmission(struct leo_sd_card *c)
{
 uint32_t resp[4];
 return command(c,12U,0U,1U,0,0,resp);
}
/* Full re-initialisation along the proven boot path: power/clock RPCs, CMD0
 * to CMD7 at 144 kHz, read0, then the 25 MHz switch with its read0 check.
 * Used after any failed CMD18, whose leftover controller/card state is
 * unknown: on hardware (2026-10-11) a CMD13-only recovery left later
 * single-block reads timing out. CMD18 stays off afterwards; counters and
 * the RPC-uncertainty latch survive. Any failure latches the fault. */
static int restart(struct leo_sd_card *c,uint8_t scratch[512])
{
 struct leo_sd_card keep=*c;int r;
 if(c->rpc_uncertain){c->faulted=1;return LEO_SD_RPC_UNCERTAIN;}
 (void)regwrite(c,0x0c,0);(void)regwrite(c,0x2c,0);
 drain_fifo(c);(void)regwrite(c,CLEAR,0x07c007ffU);
 /* MCI_POWER off (reset value) for 10 ms; power_clock then powers up/on. */
 (void)regwrite(c,0,0);
 if(delay(c,10000U)){c->faulted=1;return LEO_SD_CLOCK;}
 leo_sd_init(c,&keep.io);
 c->write_attempts=keep.write_attempts;c->write_words=keep.write_words;
 c->write_completed=keep.write_completed;c->write_result=keep.write_result;
 c->multi_reads=keep.multi_reads;c->multi_failures=keep.multi_failures;
 c->last_multi_error=keep.last_multi_error;c->fast_result=keep.fast_result;
 c->diag_status=keep.diag_status;c->diag_words=keep.diag_words;
 c->diag_left=keep.diag_left;c->diag_stop=keep.diag_stop;
 c->wide_enable=keep.wide_enable;c->wide_result=keep.wide_result;c->wide_error=keep.wide_error;
 c->wide_status=keep.wide_status;c->scr[0]=keep.scr[0];c->scr[1]=keep.scr[1];
 c->cmd18_verified=keep.cmd18_verified;c->full_bursts=keep.full_bursts;
 c->restarts=keep.restarts+1U;
 r=leo_sd_start(c);if(r)return r;
 r=leo_sd_read_sector(c,0U,scratch);if(r)return r;
 return leo_sd_transfer_clock(c,scratch);
}
/* A transfer failed in 4-bit mode. The full restart puts card (CMD0) and
 * controller (MCI_CLK rewritten by power_clock) back on one data line with
 * the original FIFO loop; CMD18 is switched on again only because its 1-bit
 * self-test passed earlier in this boot. Any restart failure latches. */
static int leave_wide(struct leo_sd_card *c,int error,uint8_t scratch[512])
{
 int r;
 c->wide_result=LEO_SD_WIDE_RUNTIME;c->wide_error=error;c->wide_status=c->status;
 r=restart(c,scratch);if(r)return r;
 if(c->cmd18_verified)c->multi_block_ok=1;
 return LEO_SD_OK;
}
/* CMD18 PIO read of count (2..LEO_SD_MULTI_MAX) sectors. Same DPSM setup as the
 * single-block path with DATA_LENGTH=count*512; FIFO drained 8 words at a time
 * while half full (cLK msm_shared). Flow control (CLK bit 12) pauses MCLK when
 * the FIFO is full, so a slow drain cannot overrun. No fault is latched here. */
static int read_multi(struct leo_sd_card *c,uint64_t sector,uint32_t count,uint32_t *words)
{
 uint32_t arg,resp[4],status,total,got=0,polls=0,last=0,n,i,stall_at=64U;uint64_t begin,now;int r,stopped;
 if(count<2U||count>LEO_SD_MULTI_MAX||sector>=c->sectors||count>c->sectors-sector||
    !ios7lab_sd_command_address(sector,c->high_capacity,&arg))return LEO_SD_ARGUMENT;
 total=count*128U;
 c->stage=9;
 r=regwrite(c,0x2c,0);if(r)return r;
 status=rd(c,LEO_SDCC,STATUS);c->status=status;
 if(status&(RXAVAIL|BIT(12)|BIT(13)))return LEO_SD_DATA;
 r=regwrite(c,CLEAR,0x07c007ffU);if(r)return r;
 r=regwrite(c,0x24,0xffffffffU);if(r)return r;
 r=regwrite(c,0x28,count*512U);if(r)return r;
 r=regwrite(c,0x2c,(512U<<4)|BIT(0)|BIT(1)|BIT(20));if(r)return r;
 r=command(c,18U,arg,1,0,1,resp);if(r)goto stop;
 if(resp[0]&R1ERR){r=LEO_SD_PROTOCOL;goto stop;}
 begin=c->io.now_ns(c->io.cookie);
 for(;;) {
  status=rd(c,LEO_SDCC,STATUS);
  if(status&DATAERR){c->status=status;r=status&BIT(3)?LEO_SD_TIMEOUT:LEO_SD_DATA;break;}
  if(status&RXAVAIL) {
   if(got==total){c->status=status;r=LEO_SD_DATA;break;}
   if(c->burst){
    /* 4-bit mode: a full FIFO (16 words; MCLK is paused by flow control
     * while it is full) is emptied on one status poll, through the owner's
     * burst read when it has one. */
    n=(status&RXFULL)?16U:(status&RXHALF)?8U:1U;if(n>total-got)n=total-got;
    if(n==16U)c->full_bursts++;
    if(c->io.read_fifo){c->io.read_fifo(c->io.cookie,words+got,n);got+=n;}
    else for(i=0;i<n;++i){words[got]=rd(c,LEO_SDCC,FIFO);++got;}
    /* Self-test only: stop draining for a while so that the FIFO fills and
     * both the flow-control pause and the 16-word path are exercised. */
    if(c->stall_test&&got<total&&got>=stall_at){stall_at=got+256U;r=delay(c,200U);if(r)break;}
    continue;
   }
   n=(status&RXHALF)?8U:1U;if(n>total-got)n=total-got;
   for(i=0;i<n;++i){words[got]=rd(c,LEO_SDCC,FIFO);++got;}
   continue;
  }
  if(status&DATAEND) {
   c->status=status;
   r=(got==total&&rd(c,LEO_SDCC,0x30)==0U)?LEO_SD_OK:LEO_SD_SHORT;break;
  }
  /* 2 s without progress, checked every 1024 idle polls (time reads are slow). */
  if(++polls>=1024U) {
   polls=0;now=c->io.now_ns(c->io.cookie);
   if(got!=last){last=got;begin=now;}
   else if(now-begin>=2ULL*SECOND){c->status=status;r=LEO_SD_TIMEOUT;break;}
  }
 }
stop:
 {
  uint32_t left=rd(c,LEO_SDCC,0x30);uint32_t last_status=c->status;
  stopped=stop_transmission(c);
  {int idle=regwrite(c,0x2c,0);if(stopped==LEO_SD_OK)stopped=idle;}
  if(r==LEO_SD_OK)r=stopped;
  if(r!=LEO_SD_OK){c->diag_status=last_status;c->diag_words=got;c->diag_left=left;c->diag_stop=stopped;}
 }
 return r;
}
int leo_sd_read_sectors(struct leo_sd_card *c,uint64_t sector,uint32_t count,uint32_t *words)
{
 uint32_t i;int r;
 if(!c||!words||!count||sector>=c->sectors||count>c->sectors-sector)return LEO_SD_ARGUMENT;
 if(!c->initialized||c->faulted)return LEO_SD_FAULTED;
 /* Keep CMD18 (and the card's read-ahead before CMD12) away from the last
  * 256 card sectors, where read-ahead could raise OUT_OF_RANGE. */
 if(count>=2U&&count<=LEO_SD_MULTI_MAX&&c->multi_block_ok&&c->sectors-sector-count>=256U) {
  r=read_multi(c,sector,count,words);
  if(r==LEO_SD_OK){c->multi_reads++;return r;}
  c->multi_failures++;c->last_multi_error=r;
  if(c->bus_width==4U){
   /* 4-bit mode: leave it and repeat this transfer once on the 1-bit CMD18
    * path that passed its self-test earlier in this boot. */
   r=leave_wide(c,r,(uint8_t *)words);if(r)return r;
   if(c->multi_block_ok){
    r=read_multi(c,sector,count,words);
    if(r==LEO_SD_OK){c->multi_reads++;return r;}
    c->multi_failures++;c->last_multi_error=r;
   }
  }
  if(r!=LEO_SD_OK){
   /* A 1-bit CMD18 failed at runtime: back to the proven single-block path
    * for the rest of the boot, after a full restart (the caller's buffer is
    * scratch). */
   c->multi_block_ok=0;c->cmd18_verified=0;
   r=restart(c,(uint8_t *)words);if(r)return r;
  }
 }
 for(i=0;i<count;++i) {
  r=leo_sd_read_sector(c,sector+i,(uint8_t *)(words+128U*i));if(r)return r;
 }
 return LEO_SD_OK;
}
static int same_words(const uint32_t *a,const uint32_t *b,uint32_t words)
{
 uint32_t i;
 for(i=0;i<words;++i)if(a[i]!=b[i])return 0;
 return 1;
}
static int read_singles(struct leo_sd_card *c,uint64_t first,uint32_t count,uint32_t *words)
{
 uint32_t i;int r;
 for(i=0;i<count;++i){r=read_single(c,first+i,(uint8_t *)(words+128U*i));if(r)return r;}
 return LEO_SD_OK;
}
static uint32_t le32(const uint8_t *p)
{ return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24); }
/* Self-test range: the first FAT sectors of the first FAT32 partition (dense,
 * distinct data on a used card), else sector 0. Sector 0 is the MBR. */
static int test_base(struct leo_sd_card *c,uint32_t sectors,uint32_t *scratch,uint64_t *base)
{
 const uint8_t *b=(const uint8_t *)scratch;uint32_t start,reserved;int r;
 *base=0;
 r=read_single(c,0U,(uint8_t *)scratch);if(r)return r;
 if(b[510]!=0x55||b[511]!=0xaa||(b[450]!=0x0b&&b[450]!=0x0c))return LEO_SD_OK;
 start=le32(b+454);
 if(!start||start>=c->sectors)return LEO_SD_OK;
 r=read_single(c,start,(uint8_t *)scratch);if(r)return r;
 reserved=(uint32_t)b[14]|((uint32_t)b[15]<<8);
 if(b[510]!=0x55||b[511]!=0xaa||b[11]!=0||b[12]!=2||!reserved||
    (uint64_t)start+reserved+sectors+256U>c->sectors)return LEO_SD_OK;
 *base=(uint64_t)start+reserved;return LEO_SD_OK;
}
/* ACMD51: the 8-byte SCR as two FIFO words, 1-bit bus, same DPSM setup and
 * completion rules as the single-block read. SCR byte 0 is word[0] bits 7:0. */
static int read_scr(struct leo_sd_card *c,uint32_t scr[2])
{
 uint32_t resp[4],status,n=0,words=0;uint64_t begin;int r;
 r=command(c,55U,c->rca,1U,0,0,resp);if(r)return r;
 if((resp[0]&R1ERR)||!(resp[0]&BIT(5)))return LEO_SD_PROTOCOL;
 r=regwrite(c,0x2c,0);if(r)return r;
 status=rd(c,LEO_SDCC,STATUS);c->status=status;
 if(status&(RXAVAIL|BIT(12)|BIT(13)))return LEO_SD_DATA;
 r=regwrite(c,CLEAR,0x07c007ffU);if(r)return r;
 r=regwrite(c,0x24,0xffffffffU);if(r)return r;
 r=regwrite(c,0x28,8U);if(r)return r;
 r=regwrite(c,0x2c,(8U<<4)|BIT(0)|BIT(1)|BIT(20));if(r)return r;
 r=command(c,51U,0U,1,0,1,resp);if(r)goto stop;
 if(resp[0]&R1ERR){r=LEO_SD_PROTOCOL;goto stop;}
 begin=c->io.now_ns(c->io.cookie);
 for(;;) {
  status=rd(c,LEO_SDCC,STATUS);c->status=status;
  if(status&DATAERR){r=status&BIT(3)?LEO_SD_TIMEOUT:LEO_SD_DATA;break;}
  if(status&RXAVAIL) {
   if(words==2U){r=LEO_SD_DATA;break;}
   scr[words++]=rd(c,LEO_SDCC,FIFO);
  }
  if((status&DATAEND)&&!(status&RXAVAIL)) {
   r=(words==2U&&rd(c,LEO_SDCC,0x30)==0U)?LEO_SD_OK:LEO_SD_SHORT;break;
  }
  if(expired(c,begin,2ULL*SECOND,++n)){r=LEO_SD_TIMEOUT;break;}
 }
stop:
 {int stopped=regwrite(c,0x2c,0);if(r==LEO_SD_OK)r=stopped;}
 return r;
}
/* Every data line must carry both levels in both nibbles of the reference,
 * or a line stuck at one level could pass the comparison: over all bytes the
 * OR must be 0xff and the AND 0x00 (DAT3..0 carry bits 7..4, then 3..0). */
static int diverse(const uint32_t *reference,uint32_t words)
{
 uint32_t i,any=0,all=0xffffffffU;
 for(i=0;i<words;++i){any|=reference[i];all&=reference[i];}
 any|=any>>16;any|=any>>8;all&=all>>16;all&=all>>8;
 return (any&0xffU)==0xffU&&(all&0xffU)==0U;
}
/* 4-bit data bus on top of an accepted 1-bit CMD18 path (multi_block_ok and
 * cmd18_verified are set, `reference` holds the 1-bit single-block reads of
 * [base,base+sectors)). Order as Linux mmc/sd.c + msm_sdcc set_ios: SCR bus
 * widths, ACMD6 with argument 2, then WIDEBUS in MCI_CLK, read back. Kept only
 * if 4-bit single-block reads, a stalled CMD18 of the whole range and a
 * 2-sector CMD18 all return the reference. Anything else: full restart (the
 * card is on one line again after CMD0), CMD18 self-test repeated on 1-bit,
 * and if that now fails, restart again and verify single-block reads, exactly
 * as leo_sd_fast_setup does for a rejected CMD18. */
static int wide_setup(struct leo_sd_card *c,uint32_t *reference,uint32_t *scratch,uint32_t sectors,uint64_t base)
{
 uint32_t words=sectors*128U,resp[4];int r,reason;
 if(!diverse(reference,words)){c->wide_result=LEO_SD_WIDE_TESTDATA;return LEO_SD_OK;}
 c->stage=14;
 r=read_scr(c,c->scr);
 if(r){reason=LEO_SD_WIDE_SCR;goto back;}
 /* SD_BUS_WIDTHS is SCR byte 1 bits 3:0; bit 2 = 4-bit. Nothing was changed. */
 if(!((c->scr[0]>>8)&4U)){c->wide_result=LEO_SD_WIDE_UNSUPPORTED;c->stage=13;return LEO_SD_OK;}
 r=ready(c);if(r){reason=LEO_SD_WIDE_SCR;goto back;}
 c->stage=15;
 r=command(c,55U,c->rca,1U,0,0,resp);
 if(r==LEO_SD_OK&&((resp[0]&R1ERR)||!(resp[0]&BIT(5))))r=LEO_SD_PROTOCOL;
 if(r==LEO_SD_OK)r=command(c,6U,2U,1U,0,0,resp);
 if(r==LEO_SD_OK&&(resp[0]&R1ERR))r=LEO_SD_PROTOCOL;
 if(r){reason=LEO_SD_WIDE_ACMD6;goto back;}
 r=regwrite(c,4,CLK_ONEBIT|CLK_WIDE4);
 if(r==LEO_SD_OK&&rd(c,LEO_SDCC,4)!=(CLK_ONEBIT|CLK_WIDE4))r=LEO_SD_PROTOCOL;
 if(r){reason=LEO_SD_WIDE_HOST;goto back;}
 c->bus_width=4U;c->burst=1;
 c->stage=16;
 reason=LEO_SD_WIDE_READ;
 r=ready(c);if(r)goto back;
 r=read_singles(c,base,sectors,scratch);if(r)goto back;
 if(!same_words(reference,scratch,words)){r=LEO_SD_PROTOCOL;reason=LEO_SD_WIDE_MISMATCH;goto back;}
 c->stall_test=1;r=read_multi(c,base,sectors,scratch);c->stall_test=0;if(r)goto back;
 if(!same_words(reference,scratch,words)){r=LEO_SD_PROTOCOL;reason=LEO_SD_WIDE_MISMATCH;goto back;}
 r=read_multi(c,base+1U,2U,scratch);if(r)goto back;
 if(!same_words(reference+128U,scratch,256U)){r=LEO_SD_PROTOCOL;reason=LEO_SD_WIDE_MISMATCH;goto back;}
 c->wide_result=LEO_SD_WIDE_ACTIVE;c->wide_error=0;c->stage=13;return LEO_SD_OK;
back:
 c->stall_test=0;c->wide_result=reason;c->wide_error=r;c->wide_status=c->status;
 c->multi_block_ok=0;
 r=restart(c,(uint8_t *)scratch);if(r)return r;
 c->stage=11;
 r=read_multi(c,base,sectors,scratch);
 if(r==LEO_SD_OK&&same_words(reference,scratch,words)){c->multi_block_ok=1;c->stage=13;return LEO_SD_OK;}
 c->fast_result|=r==LEO_SD_OK?3U:2U;c->last_multi_error=r;c->cmd18_verified=0;
 r=restart(c,(uint8_t *)scratch);if(r)return r;
 c->stage=12;
 r=read_singles(c,base,sectors,scratch);
 if(r==LEO_SD_OK&&!same_words(reference,scratch,words))r=LEO_SD_PROTOCOL;
 if(r){c->multi_block_ok=0;c->faulted=1;return r;}
 c->stage=13;return LEO_SD_OK;
}
/* fast_result bits: 1 CMD18 data mismatch, 2 CMD18 rejected (card restarted
 * on the proven path, single-block reads verified again), 16 self-test used
 * sector 0 (no FAT32). On hardware (2026-10-11) a combined short-settle /
 * CMD18 / 4-bit attempt failed and its CMD13-only recovery did not restore
 * reads, so this tries only CMD18, with the original settle and 1-bit bus. */
int leo_sd_fast_setup(struct leo_sd_card *c,uint32_t *reference,uint32_t *scratch,uint32_t sectors)
{
 uint32_t words;uint64_t base;int r,ok;
 if(!c||!reference||!scratch||sectors<16U||sectors>LEO_SD_MULTI_MAX||sectors>c->sectors)return LEO_SD_ARGUMENT;
 if(!c->initialized||c->faulted)return LEO_SD_FAULTED;
 if(!c->fast_read0_verified||c->requested_clock_hz!=25000000U)return LEO_SD_ARGUMENT;
 words=sectors*128U;c->fast_result=0;c->multi_block_ok=0;
 c->stage=10;
 r=test_base(c,sectors,scratch,&base);if(r)goto fail;
 if(!base){
  c->fast_result|=16;
  if(c->sectors<(uint64_t)sectors+256U)return LEO_SD_OK; /* too small: stay slow */
 }
 /* Reference: the proven single-block reads. */
 r=read_singles(c,base,sectors,reference);if(r)goto fail;
 /* CMD18: the whole range, then the shortest (2 sectors) at an offset. */
 c->stage=11;
 r=read_multi(c,base,sectors,scratch);
 ok=r==LEO_SD_OK&&same_words(reference,scratch,words);
 if(ok){
  r=read_multi(c,base+1U,2U,scratch);
  ok=r==LEO_SD_OK&&same_words(reference+128U,scratch,256U);
 }
 if(ok){
  c->multi_block_ok=1;c->cmd18_verified=1;c->stage=13;
  if(!c->wide_enable){c->wide_result=LEO_SD_WIDE_DISABLED;return LEO_SD_OK;}
  return wide_setup(c,reference,scratch,sectors,base);
 }
 c->fast_result|=r==LEO_SD_OK?3U:2U;c->last_multi_error=r;
 r=restart(c,(uint8_t *)scratch);if(r)return r;
 c->stage=12;
 r=read_singles(c,base,sectors,scratch);if(r)goto fail;
 if(!same_words(reference,scratch,words)){r=LEO_SD_PROTOCOL;goto fail;}
 c->stage=13;return LEO_SD_OK;
fail:
 c->multi_block_ok=0;c->faulted=1;return r;
}
/* Write-programming readiness has a separate1s overall deadline (SD write
 * limits may extend to800ms). Existing read/start ready() stays unchanged.
 * CMD13 execution is bounded by that SAME deadline, including response polling. */
static int write_ready(struct leo_sd_card *c)
{
 uint64_t begin=c->io.now_ns(c->io.cookie);uint32_t n=0,status,resp[4];unsigned i;int r;
 for(;;){
  if(expired(c,begin,SECOND,n))return LEO_SD_TIMEOUT;
  c->command=13U;
  r=regwrite(c,0x0c,0);if(r)return r;
  r=regwrite(c,CLEAR,CMDERR|BIT(6)|BIT(7)|BIT(23));if(r)return r;
  if(expired(c,begin,SECOND,n))return LEO_SD_TIMEOUT;
  wr(c,LEO_SDCC,8,c->rca);wr(c,LEO_SDCC,0x0c,13U|BIT(6)|BIT(10));
  for(;;){
   status=rd(c,LEO_SDCC,STATUS);c->status=status;
   if(status&BIT(2))return LEO_SD_TIMEOUT;
   if(status&BIT(0))return LEO_SD_COMMAND;
   if(expired(c,begin,SECOND,++n))return LEO_SD_TIMEOUT;
   if(status&BIT(6))break;
  }
  for(i=0;i<4;++i)resp[i]=rd(c,LEO_SDCC,0x14U+4U*i);
  if(resp[0]&R1ERR)return LEO_SD_PROTOCOL;
  if((resp[0]&BIT(8))&&((resp[0]>>9)&15U)==4U)return LEO_SD_OK;
  r=delay(c,1000U);if(r)return r;
 }
}
/* One CMD24 attempt. *issued is set once the attempt counts (past the argument
 * and state checks); the caller latches the fault for an issued failure. */
static int write_once(struct leo_sd_card *c,uint64_t sector,const uint8_t bytes[512],int *issued)
{
 uint32_t arg,resp[4],status,word,n=0,words=0;uint64_t begin;unsigned i;int r;
 *issued=0;
 if(!c||!bytes||sector>=c->sectors||!ios7lab_sd_command_address(sector,c->high_capacity,&arg))return LEO_SD_ARGUMENT;
 if(!c->initialized||c->faulted)return LEO_SD_FAULTED;
 if(c->csd_write_protected)return LEO_SD_WRITE_PROTECTED;
 *issued=1;
 ++c->write_attempts;c->write_words=0;c->stage=9;
 /* Own neither an inherited command nor a FIFO. Stop is not a FIFO flush. */
 r=regwrite(c,0x2c,0);if(r)goto fail;
 status=rd(c,LEO_SDCC,STATUS);c->status=status;
 if(status&(BIT(11)|BIT(12)|BIT(13)|BIT(20)|BIT(21))){r=LEO_SD_DATA;goto fail;}
 r=ready(c);if(r)goto fail;
 r=regwrite(c,CLEAR,0x07c007ffU);if(r)goto fail;
 r=regwrite(c,0x24,0xffffffffU);if(r)goto fail;
 r=regwrite(c,0x28,512U);if(r)goto fail;
 /* Qualcomm byte-count block field; TX direction, no DMA/READ_PENDING. */
 r=regwrite(c,0x2c,(512U<<4)|BIT(0));if(r)goto fail;
 r=command(c,24U,arg,1U,0,1,resp);if(r)goto stop;
 if(resp[0]&R1ERR){r=LEO_SD_PROTOCOL;goto stop;}
 begin=c->io.now_ns(c->io.cookie);
 for(;;) {
  status=rd(c,LEO_SDCC,STATUS);c->status=status;
  if(status&DATAERR){r=status&BIT(3)?LEO_SD_TIMEOUT:LEO_SD_DATA;break;}
  if(status&CMDERR){r=status&BIT(2)?LEO_SD_TIMEOUT:LEO_SD_COMMAND;break;}
  if(status&BIT(8)) {
   if(words!=128U||rd(c,LEO_SDCC,0x30U)!=0U){r=LEO_SD_SHORT;break;}
   if(!(status&BIT(20))&&(status&BIT(18))){r=LEO_SD_OK;break;}
  }else if((status&(BIT(14)|BIT(18)))&&!(status&BIT(16))&&words<128U) {
   word=0;for(i=0;i<4U;++i)word|=(uint32_t)bytes[words*4U+i]<<(8U*i);
   wr(c,LEO_SDCC,0x80U,word);c->write_words=++words;
  }
  if(expired(c,begin,2ULL*SECOND,++n)){r=LEO_SD_TIMEOUT;break;}
 }
stop:
 {int stopped=regwrite(c,0x2c,0);if(r==LEO_SD_OK)r=stopped;}
 if(r==LEO_SD_OK) {
  status=rd(c,LEO_SDCC,STATUS);c->status=status;
  if(status&(BIT(11)|BIT(12)|BIT(13)|BIT(20)|BIT(21)))r=LEO_SD_DATA;
  /* DATAEND is not card programming completion. Preserve real error/ready bits;
   * source-supported CMD13 must report ready-for-data and TRAN before success. */
  if(r==LEO_SD_OK)r=write_ready(c);
  if(r==LEO_SD_OK){++c->write_completed;c->write_result=LEO_SD_OK;return r;}
 }
fail:
 c->write_result=r;return r;
}
int leo_sd_write_sector(struct leo_sd_card *c,uint64_t sector,const uint8_t bytes[512])
{
 int issued=0,r=write_once(c,sector,bytes,&issued);
 /* 4-bit mode only: leave it and repeat the same single-block write once on
  * the 1-bit bus (same sector, same data) before the fault is latched. */
 if(r!=LEO_SD_OK&&issued&&c->bus_width==4U){
  uint8_t scratch[512];
  r=leave_wide(c,r,scratch);if(r){c->write_result=r;return r;}
  r=write_once(c,sector,bytes,&issued);
 }
 if(r!=LEO_SD_OK&&issued)c->faulted=1;
 return r;
}
uint32_t leo_sd_csd_transfer_rate(const uint32_t words[4])
{
 static const uint32_t exponent[4]={10000U,100000U,1000000U,10000000U};
 static const uint8_t mantissa[16]={0,10,12,13,15,20,25,30,35,40,45,50,55,60,70,80};
 uint32_t raw,unit,multiplier;
 if(!words)return 0;
 raw=ios7lab_sd_csd_bits(words,103U,96U);unit=raw&7U;multiplier=(raw>>3)&15U;
 if((raw&0x80U)||unit>=4U||!multiplier)return 0;
 return exponent[unit]*mantissa[multiplier];
}
int leo_sd_transfer_clock(struct leo_sd_card *c,const uint8_t slow_reference[512])
{
 uint8_t verified[512];uint32_t status,global;unsigned i;int r;
 if(!c||!slow_reference)return LEO_SD_ARGUMENT;
 if(c->faulted||!c->initialized)return LEO_SD_FAULTED;
 if(c->rpc_uncertain)return LEO_SD_RPC_UNCERTAIN;
 if(!c->slow_read0_ok||c->requested_clock_hz!=144000U||c->transfer_clock_attempted)
  return LEO_SD_ARGUMENT;
 c->transfer_clock_attempted=1;
 c->csd_transfer_hz=leo_sd_csd_transfer_rate(c->csd);
 /* Only known default25MHz is requested, not arbitrary rounded/high-speed rates. */
 if(c->csd_transfer_hz<25000000U)return LEO_SD_OK;
 c->stage=7;
 status=rd(c,LEO_SDCC,STATUS);c->status=status;
 if(status&(BIT(11)|BIT(12)|BIT(13)|BIT(21))){r=LEO_SD_DATA;goto fail;}
 r=ready(c);if(r)goto fail;
 c->requested_clock_hz=25000000U;c->requested_selector=7U;
 r=rpc_values(c,50U,16U,0U);if(r)goto fail;
 r=rpc_values(c,58U,67U,7U);if(r)goto fail;
 r=rpc_values(c,50U,67U,0U);if(r)goto fail;
 if(c->io.clock_mask)c->io.clock_mask(c->io.cookie,BIT(8),BIT(8));
 else{global=rd(c,LEO_CLOCK,0);wr(c,LEO_CLOCK,0,global|BIT(8));}
 if(!(rd(c,LEO_CLOCK,0)&BIT(8))){r=LEO_SD_CLOCK;goto fail;}
 /* Existing one-bit enable/flow/feedback and conservative50us delay preserved. */
 r=regwrite(c,4,BIT(8)|BIT(12)|BIT(15));if(r)goto fail;
 c->stage=8;r=ready(c);if(r)goto fail;
 r=leo_sd_read_sector(c,0U,verified);if(r)goto fail;
 for(i=0;i<512U;++i)if(verified[i]!=slow_reference[i]){r=LEO_SD_PROTOCOL;goto fail;}
 c->stage=8;c->fast_read0_verified=1;return LEO_SD_OK;
fail:
 /* Never clear uncertainty/faults, retry RPCs or quietly fall back after issue. */
 c->faulted=1;return r;
}
