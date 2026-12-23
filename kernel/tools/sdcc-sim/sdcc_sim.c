/* Host simulation of the QSD8250 SDCC (PL180-style registers as used by
 * leo_sdcc.c), the proc_comm mailbox and an SDHC card, to exercise the real
 * driver: boot init (leo_sd_start, read0, 25 MHz switch), the CMD18 self-test
 * (leo_sd_fast_setup) and its full-restart fallback, and runtime CMD18
 * failures in leo_sd_read_sectors, and the 4-bit bus setup (ACMD51, ACMD6,
 * MCI_CLK WIDEBUS) with its self-test and fallbacks. It models
 * command/state/FIFO semantics, not electrical timing: a card/host bus width
 * mismatch is a data CRC error. Card data is generated per sector.
 *
 * Build/run: tools/sdcc-sim/run.sh
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "leo_sdcc.h"

#define BIT(n) (1U<<(n))
#define FAT_START 8192U
#define FAT_RESERVED 32U
/* CSD of the user's 8 GB SDHC card (boot log): 25 MHz, 15564800 sectors. */
static const uint32_t CSD[4]={0x400e0032U,0x5b590000U,0x3b5f7f80U,0x064000caU};
#define CARD_SECTORS 15564800ULL

static struct sim {
 uint64_t t;
 uint32_t clk,arg,resp[4],dlen,dctl,dcount,status,power,clock_reg,proc0,proc4;
 uint32_t fifo[16];unsigned fhead,fcount;
 int state,app,width,stuck;uint32_t pend;
 int stream;uint64_t ssector,first;uint32_t soffset;int smulti;
 int xfer_error;
 /* fault injection */
 int no_cmd18,multi_corrupt,fail_cmd18_number,stick_on_cmd18_fail,mbr_plain;
 unsigned n17,n18,n12,n0,inits;
 /* 4-bit bus: SCR stream, fault injection, counters; CMD24 */
 int scr_stream,scr_no4,no_acmd6,clk_no_wide,wide_corrupt,wide_crc_cmd18,wide_crc_cmd17,wide_crc_write,blank;
 unsigned n51,nacmd6,wide_reads,fifo_bursts16,nwrite;
 int wstream;uint64_t wsector;uint32_t wwords[128],wgot;
} S;
static int host4(void){return ((S.clk>>10)&3U)==2U;}

static void fail(const char *what,int line)
{ fprintf(stderr,"FAIL line %d: %s\n",line,what);exit(1); }
#define CHECK(x) do{if(!(x))fail(#x,__LINE__);}while(0)

static void sector_bytes(uint64_t sector,uint8_t out[512])
{
 uint32_t x=(uint32_t)(sector*2654435761U)^0x5bd1e995U,i;
 for(i=0;i<512;++i){x=x*1103515245U+12345U;out[i]=(uint8_t)(x>>16);}
 if(S.blank&&sector>FAT_START)memset(out,0,512);
 if(sector==0){
  memset(out,0,512);
  if(!S.mbr_plain){out[450]=0x0c;out[454]=FAT_START&0xff;out[455]=(FAT_START>>8)&0xff;}
  out[510]=0x55;out[511]=0xaa;
 }else if(sector==FAT_START){
  memset(out,0,512);out[11]=0;out[12]=2;out[14]=FAT_RESERVED;out[510]=0x55;out[511]=0xaa;
 }
}
static uint32_t disk_word(uint64_t sector,uint32_t offset)
{
 uint8_t b[512];const uint8_t *p=b+offset;sector_bytes(sector,b);
 return (uint32_t)p[0]|((uint32_t)p[1]<<8)|((uint32_t)p[2]<<16)|((uint32_t)p[3]<<24);
}
static void respond(uint32_t r0)
{ S.resp[0]=r0;S.status|=BIT(6); }
static void r1(uint32_t extra,int state)
{ respond(((uint32_t)state<<9)|BIT(8)|extra|S.pend);S.pend=0; }
static void illegal(void){ S.pend|=BIT(22);S.status|=BIT(2); }
static void command(uint32_t value)
{
 uint32_t idx=value&0x3fU;int was_app=S.app;
 S.status&=~(BIT(0)|BIT(2)|BIT(6)|BIT(7)|BIT(23));
 S.app=0;
 if(was_app&&idx==41U){S.state=1;respond(0xc0ff8000U);return;}
 if(was_app&&idx==6U){
  if(S.state!=4||S.no_acmd6){illegal();return;}
  S.nacmd6++;S.width=(S.arg&3U)==2U?4:1;r1(0,4);return;
 }
 if(was_app&&idx==51U){
  if(S.state!=4){illegal();return;}
  S.n51++;r1(0,4);S.state=5;S.stream=1;S.scr_stream=1;S.soffset=0;S.smulti=0;S.xfer_error=0;return;
 }
 switch(idx){
 case 0:
  S.n0++;S.state=0;S.width=1;S.stream=0;S.scr_stream=0;S.wstream=0;S.pend=0;S.status|=BIT(7);return;
 case 2:
  if(S.state!=1){illegal();return;}
  S.state=2;S.resp[0]=0x00000041U;S.resp[1]=0x50505344U;S.resp[2]=0x00128000U;S.resp[3]=0x07015514U;S.status|=BIT(6);return;
 case 3:
  if(S.state!=2&&S.state!=3){illegal();return;}
  S.state=3;respond(0x12340000U|(2U<<9));return;
 case 7:
  if(S.state!=3||S.arg!=0x12340000U){illegal();return;}
  S.state=4;r1(0,3);if(value&BIT(11))S.status|=BIT(23);return;
 case 8:
  respond(S.arg&0xfffU);return;
 case 9:
  if(S.state!=3){illegal();return;}
  memcpy(S.resp,CSD,sizeof(CSD));S.status|=BIT(6);return;
 case 12:
  S.n12++;
  if(S.state!=5){illegal();return;}
  S.state=4;S.stream=0;r1(0,5);return;
 case 13:
  if(S.state<3){illegal();return;}
  r1(0,S.state);return;
 case 16:
  r1(0,S.state);return;
 case 17: case 18:
  if(S.state!=4){illegal();return;}
  if(idx==18&&S.no_cmd18){illegal();return;}
  if(S.arg>=CARD_SECTORS){r1(BIT(31),4);return;}
  if(idx==17)S.n17++;else S.n18++;
  r1(0,4);
  S.state=5;S.stream=1;S.scr_stream=0;S.ssector=S.first=S.arg;S.soffset=0;S.smulti=idx==18;
  S.xfer_error=idx==18&&S.fail_cmd18_number&&(int)S.n18==S.fail_cmd18_number;
  if(S.width==4&&host4()){
   S.wide_reads++;
   if((idx==18&&S.wide_crc_cmd18&&!--S.wide_crc_cmd18)||(idx==17&&S.wide_crc_cmd17&&!--S.wide_crc_cmd17))S.xfer_error=2;
  }
  return;
 case 24:
  if(S.state!=4){illegal();return;}
  if(S.arg>=CARD_SECTORS){r1(BIT(31),4);return;}
  S.nwrite++;r1(0,4);S.wstream=1;S.wsector=S.arg;S.wgot=0;return;
 case 55:
  if(S.state==2){illegal();return;}
  S.app=1;r1(BIT(5),S.state);return;
 default:
  illegal();return;
 }
}
/* Move card data into the FIFO (called on every STATUS read = time passing). */
static void advance(void)
{
 unsigned k;
 if(!(S.dctl&1U)||!S.stream||!S.dcount||S.stuck)return;
 /* Card and host disagree on the number of data lines: data CRC error. */
 if((S.width==4)!=host4()){S.status|=BIT(1);S.dcount=0;S.stream=0;S.scr_stream=0;S.state=4;return;}
 if(S.scr_stream){
  /* SCR: structure 0 / spec 2, security 2 + bus widths 1 and 4 (or 1 only). */
  static const uint8_t scr[8]={0x02,0x25,0x00,0x00,0,0,0,0};
  while(S.fcount<16U&&S.dcount){
   uint8_t b[4];memcpy(b,scr+S.soffset,4);if(S.soffset==0&&S.scr_no4)b[1]=0x21;
   S.fifo[(S.fhead+S.fcount)%16U]=(uint32_t)b[0]|((uint32_t)b[1]<<8)|((uint32_t)b[2]<<16)|((uint32_t)b[3]<<24);
   S.fcount++;S.soffset+=4U;S.dcount-=4U;
  }
  if(!S.dcount){S.status|=BIT(8)|BIT(10);S.stream=0;S.scr_stream=0;S.state=4;}
  return;
 }
 for(k=0;k<4U&&S.fcount<16U&&S.dcount;++k){
  uint64_t src=S.ssector;
  if(S.xfer_error==2&&S.dcount<=S.dlen/2U){S.status|=BIT(1);S.dcount=0;return;}
  if(S.xfer_error&&S.dcount<=S.dlen/2U){
   S.status|=BIT(1);S.dcount=0;
   /* Hardware-observed failure mode: the data path stays dead until the
    * controller is powered up again by a full re-initialisation. */
   if(S.stick_on_cmd18_fail)S.stuck=1;
   return;
  }
  if(S.multi_corrupt&&S.smulti&&S.ssector!=S.first)src=S.first;
  S.fifo[(S.fhead+S.fcount)%16U]=disk_word(src,S.soffset)^((S.wide_corrupt&&S.width==4&&S.soffset==8U)?0x00100000U:0U);S.fcount++;
  S.soffset+=4U;S.dcount-=4U;
  if(S.soffset==512U){
   S.soffset=0;S.ssector++;
   if(!S.smulti){S.stream=0;S.state=4;}
  }
 }
 if(!S.dcount)S.status|=BIT(8)|BIT(10);
}
static unsigned atomic_gate_calls;
static void sim_clock_mask(void *cookie,uint32_t mask,uint32_t bits){(void)cookie;CHECK(mask==(1U<<8));S.clock_reg|=1U<<7;S.clock_reg=(S.clock_reg&~mask)|(bits&mask);atomic_gate_calls++;}
static uint32_t sim_read(void *cookie,unsigned region,unsigned off)
{
 (void)cookie;S.t+=100U;
 if(region==LEO_PROC){
  if(off==0)return S.proc0;
  if(off==4)return S.proc4;
  if(off==0x14)return 1;
  return 0;
 }
 if(region==LEO_CLOCK)return S.clock_reg;
 if(region!=LEO_SDCC)return 0;
 if(off==0x34U){
  uint32_t v;advance();
  v=S.status;
  if(S.fcount)v|=BIT(21);
  if(S.fcount>=8U)v|=BIT(15);
  if(S.fcount==16U)v|=BIT(17);
  if(S.wstream&&(S.dctl&1U)&&!(S.dctl&2U)){if(S.dcount)v|=BIT(12)|BIT(14)|BIT(18);else v|=BIT(18);}
  if((S.dctl&1U)&&S.dcount)v|=BIT(13);
  return v;
 }
 if(off>=0x80U&&off<0xc0U){
  uint32_t w;
  if(!S.fcount)fail("FIFO read while empty",__LINE__);
  w=S.fifo[S.fhead];S.fhead=(S.fhead+1U)%16U;S.fcount--;return w;
 }
 if(off>=0x14U&&off<=0x20U)return S.resp[(off-0x14U)/4U];
 if(off==0x30U)return S.dcount;
 if(off==0x04U)return S.clk;
 return 0;
}
static void sim_write(void *cookie,unsigned region,unsigned off,uint32_t v)
{
 (void)cookie;S.t+=100U;
 if(region==LEO_PROC){if(off==0)S.proc0=v;return;}
 if(region==LEO_CSR){if(off==0x418){S.proc0=1;S.proc4=3;}return;}
 if(region==LEO_CLOCK){fail("unprotected shared clock write",__LINE__);return;}
 if(region!=LEO_SDCC)return;
 if(off==0x80U){
  if(!S.wstream||!(S.dctl&1U)||(S.dctl&2U)||!S.dcount)fail("FIFO write without a write transfer",__LINE__);
  if((S.width==4)!=host4()){S.status|=BIT(1);S.dcount=0;S.wstream=0;return;}
  S.wwords[S.wgot++]=v;S.dcount-=4U;
  if(!S.dcount){
   if(S.width==4&&S.wide_crc_write&&!--S.wide_crc_write)S.status|=BIT(1);else S.status|=BIT(8)|BIT(10);
   S.wstream=2; /* complete: TXFIFOEMPTY until DATACTRL is cleared */
  }
  return;
 }
 switch(off){
 case 0x00:S.power=v;if(v==3U){S.stuck=0;S.inits++;}break;
 case 0x04:S.clk=S.clk_no_wide?(v&~(3U<<10)):v;break;
 case 0x08:S.arg=v;break;
 case 0x0c:if(v&BIT(10))command(v);break;
 case 0x28:S.dlen=v;S.dcount=v;break;
 case 0x2c:S.dctl=v;if(!(v&1U))S.dcount=0;break;
 case 0x38:S.status&=~(v&0x07c007ffU);break;
 default:break;
 }
}
static uint64_t sim_now(void *cookie){(void)cookie;return S.t;}
/* Time passes: in 4-bit mode the card keeps sending until the FIFO is full
 * (flow control then pauses the clock). The 1-bit tests keep their timing. */
static int sim_delay(void *cookie,uint32_t us)
{
 (void)cookie;S.t+=(uint64_t)us*1000U;
 if(S.width==4&&host4()&&us>=100U){unsigned k;for(k=0;k<8U;++k)advance();}
 return 1;
}
static void sim_read_fifo(void *cookie,uint32_t *out,unsigned words)
{
 unsigned i;(void)cookie;S.t+=100U;
 if(words==16U)S.fifo_bursts16++;
 for(i=0;i<words;++i){
  if(!S.fcount)fail("FIFO burst read while empty",__LINE__);
  out[i]=S.fifo[S.fhead];S.fhead=(S.fhead+1U)%16U;S.fcount--;
 }
}

static struct leo_sd_card card;
static uint32_t ref[16*128],scr[LEO_SD_MULTI_MAX*128];
static uint8_t expect[LEO_SD_MULTI_MAX*512];

static int use_burst;
/* Fresh card and the real boot sequence of IOS7LeoSDCC2::start. */
static void boot(void)
{
 struct leo_sd_io io={0,sim_read,sim_write,sim_now,sim_delay,3000000U,0,sim_clock_mask,use_burst?sim_read_fifo:0};
 uint8_t s0[512];
 int no18=S.no_cmd18,corrupt=S.multi_corrupt,stick=S.stick_on_cmd18_fail,plain=S.mbr_plain;
 struct sim keep=S;
 memset(&S,0,sizeof(S));S.state=0;S.width=1;S.t=1;
 S.no_cmd18=no18;S.multi_corrupt=corrupt;S.stick_on_cmd18_fail=stick;S.mbr_plain=plain;
 S.scr_no4=keep.scr_no4;S.no_acmd6=keep.no_acmd6;S.clk_no_wide=keep.clk_no_wide;S.wide_corrupt=keep.wide_corrupt;
 S.wide_crc_cmd18=keep.wide_crc_cmd18;S.wide_crc_cmd17=keep.wide_crc_cmd17;S.wide_crc_write=keep.wide_crc_write;S.blank=keep.blank;
 leo_sd_init(&card,&io);
 CHECK(leo_sd_start(&card)==LEO_SD_OK);
 CHECK(leo_sd_read_sector(&card,0,s0)==LEO_SD_OK);
 CHECK(leo_sd_transfer_clock(&card,s0)==LEO_SD_OK);
 CHECK(atomic_gate_calls>=2&&(S.clock_reg&(1U<<7)));
 CHECK(card.fast_read0_verified&&card.requested_clock_hz==25000000U&&card.sectors==CARD_SECTORS);
}
static void faults(int no18,int corrupt,int stick,int plain)
{
 S.no_cmd18=no18;S.multi_corrupt=corrupt;S.stick_on_cmd18_fail=stick;S.mbr_plain=plain;
 S.scr_no4=S.no_acmd6=S.clk_no_wide=S.wide_corrupt=S.wide_crc_cmd18=S.wide_crc_cmd17=S.wide_crc_write=S.blank=0;
}
/* Boot with the 4-bit attempt allowed, as IOS7LeoSDCC2::start does by default. */
static int wide_boot(void)
{
 boot();card.wide_enable=1;
 return leo_sd_fast_setup(&card,ref,scr,16);
}
static void write_check(uint64_t sector)
{
 uint8_t data[512];unsigned i;
 for(i=0;i<512;++i)data[i]=(uint8_t)(i*7U+3U);
 CHECK(leo_sd_write_sector(&card,sector,data)==LEO_SD_OK);
 CHECK(S.wsector==sector&&S.wgot==128U&&!memcmp(S.wwords,data,512)&&!card.faulted);
}
static void verify_reads(void)
{
 static const uint64_t cases[][2]={{0,1},{1,2},{FAT_START,128},{100,7},{5000,128},{777,3},
  {CARD_SECTORS-300,40},{CARD_SECTORS-10,5},{CARD_SECTORS-1,1}};
 unsigned i,k;
 for(i=0;i<sizeof(cases)/sizeof(cases[0]);++i){
  CHECK(leo_sd_read_sectors(&card,cases[i][0],(uint32_t)cases[i][1],scr)==LEO_SD_OK);
  for(k=0;k<cases[i][1];++k)sector_bytes(cases[i][0]+k,expect+512U*k);
  CHECK(!memcmp(scr,expect,(size_t)cases[i][1]*512U));
 }
 CHECK(!card.faulted);
}
int main(void)
{
 unsigned before;int r;

 /* 1. Healthy card: CMD18 enabled. */
 faults(0,0,0,0);boot();
 r=leo_sd_fast_setup(&card,ref,scr,16);
 printf("healthy: r=%d multi=%d rejected=%x restarts=%u\n",r,card.multi_block_ok,card.fast_result,card.restarts);
 CHECK(r==LEO_SD_OK&&card.multi_block_ok&&card.fast_result==0&&card.restarts==0);
 before=S.n18;verify_reads();
 CHECK(S.n18-before==6U); /* single-sector and the two near-end cases use CMD17 */

 /* 2. CMD18 not supported: restart, single-block reads. */
 faults(1,0,0,0);boot();
 r=leo_sd_fast_setup(&card,ref,scr,16);
 printf("no-cmd18: r=%d multi=%d rejected=%x restarts=%u cmd0=%u\n",r,card.multi_block_ok,card.fast_result,card.restarts,S.n0);
 CHECK(r==LEO_SD_OK&&!card.multi_block_ok&&card.fast_result==2&&card.restarts==1&&S.n0==2);
 verify_reads();

 /* 3. Multi-block data wrong after the first block. */
 faults(0,1,0,0);boot();
 r=leo_sd_fast_setup(&card,ref,scr,16);
 printf("multi-corrupt: r=%d multi=%d rejected=%x restarts=%u\n",r,card.multi_block_ok,card.fast_result,card.restarts);
 CHECK(r==LEO_SD_OK&&!card.multi_block_ok&&card.fast_result==3&&card.restarts==1);
 verify_reads();

 /* 4. Hardware-observed mode: a failed CMD18 leaves the data path dead until
  * re-initialisation. Self-test failure -> restart -> reads work. */
 faults(0,0,1,0);boot();S.fail_cmd18_number=1;
 r=leo_sd_fast_setup(&card,ref,scr,16);
 printf("stuck-after-fail (setup): r=%d multi=%d rejected=%x restarts=%u diag=%08x/%u/%u/%d\n",
  r,card.multi_block_ok,card.fast_result,card.restarts,card.diag_status,card.diag_words,card.diag_left,card.diag_stop);
 CHECK(r==LEO_SD_OK&&!card.multi_block_ok&&card.fast_result==2&&card.restarts==1&&!S.stuck);
 S.fail_cmd18_number=0;verify_reads();

 /* 5. Same failure at runtime: restart, request served, CMD18 off. */
 faults(0,0,1,0);boot();
 CHECK(leo_sd_fast_setup(&card,ref,scr,16)==LEO_SD_OK&&card.multi_block_ok);
 S.fail_cmd18_number=(int)S.n18+1;
 r=leo_sd_read_sectors(&card,5000,64,scr);
 for(unsigned k=0;k<64;++k)sector_bytes(5000+k,expect+512U*k);
 printf("stuck-after-fail (runtime): r=%d failures=%u multi=%d restarts=%u faulted=%d\n",r,card.multi_failures,card.multi_block_ok,card.restarts,card.faulted);
 CHECK(r==LEO_SD_OK&&!memcmp(scr,expect,64U*512U)&&card.multi_failures==1U&&!card.multi_block_ok&&card.restarts==1&&!card.faulted);
 S.fail_cmd18_number=0;before=S.n18;verify_reads();CHECK(S.n18==before);

 /* 6. No FAT32 partition: self-test on sector 0.. */
 faults(0,0,0,1);boot();
 r=leo_sd_fast_setup(&card,ref,scr,16);
 printf("plain-mbr: r=%d multi=%d rejected=%x\n",r,card.multi_block_ok,card.fast_result);
 CHECK(r==LEO_SD_OK&&card.multi_block_ok&&card.fast_result==16);
 verify_reads();

 /* 7. Not at the verified 25 MHz clock: nothing changes. */
 faults(0,0,0,0);boot();card.fast_read0_verified=0;
 CHECK(leo_sd_fast_setup(&card,ref,scr,16)==LEO_SD_ARGUMENT&&!card.multi_block_ok&&!card.restarts);
 card.fast_read0_verified=1;verify_reads();

 /* 8. 4-bit bus accepted: SCR, ACMD6, WIDEBUS, self-test; burst reads. */
 for(use_burst=0;use_burst<=1;++use_burst){
  faults(0,0,0,0);r=wide_boot();
  printf("wide (burst callback %d): r=%d width=%u wide=%d multi=%d restarts=%u scr=%08x full=%u/%u\n",use_burst,r,card.bus_width,
   card.wide_result,card.multi_block_ok,card.restarts,card.scr[0],card.full_bursts,S.fifo_bursts16);
  CHECK(r==LEO_SD_OK&&card.bus_width==4U&&card.wide_result==LEO_SD_WIDE_ACTIVE&&card.multi_block_ok&&card.restarts==0);
  CHECK(S.width==4&&host4()&&S.n51==1U&&S.nacmd6==1U&&card.full_bursts>0U&&(!use_burst||S.fifo_bursts16==card.full_bursts));
  before=S.n18;verify_reads();CHECK(S.n18-before==6U&&card.bus_width==4U);
  write_check(4242);CHECK(card.bus_width==4U);
 }
 use_burst=1;

 /* 9. Card without 4-bit in its SCR: nothing changed, no restart. */
 faults(0,0,0,0);S.scr_no4=1;r=wide_boot();
 printf("scr-no-4bit: r=%d width=%u wide=%d multi=%d restarts=%u\n",r,card.bus_width,card.wide_result,card.multi_block_ok,card.restarts);
 CHECK(r==LEO_SD_OK&&card.bus_width==1U&&card.wide_result==LEO_SD_WIDE_UNSUPPORTED&&card.multi_block_ok&&card.restarts==0&&S.nacmd6==0U);
 verify_reads();

 /* 10. ACMD6 rejected: restart, CMD18 self-test again on 1-bit. */
 faults(0,0,0,0);S.no_acmd6=1;r=wide_boot();
 printf("no-acmd6: r=%d width=%u wide=%d err=%d multi=%d restarts=%u\n",r,card.bus_width,card.wide_result,card.wide_error,card.multi_block_ok,card.restarts);
 CHECK(r==LEO_SD_OK&&card.bus_width==1U&&card.wide_result==LEO_SD_WIDE_ACMD6&&card.multi_block_ok&&card.restarts==1&&S.width==1&&!host4());
 before=S.n18;verify_reads();CHECK(S.n18-before==6U);

 /* 11. Controller does not keep WIDEBUS: the card is already on 4 lines;
  * restart brings both back to one. */
 faults(0,0,0,0);S.clk_no_wide=1;r=wide_boot();
 printf("clk-no-wide: r=%d width=%u wide=%d multi=%d restarts=%u\n",r,card.bus_width,card.wide_result,card.multi_block_ok,card.restarts);
 CHECK(r==LEO_SD_OK&&card.bus_width==1U&&card.wide_result==LEO_SD_WIDE_HOST&&card.multi_block_ok&&card.restarts==1&&S.width==1);
 verify_reads();

 /* 12. 4-bit data differs from the 1-bit reference. */
 faults(0,0,0,0);S.wide_corrupt=1;r=wide_boot();
 printf("wide-corrupt: r=%d width=%u wide=%d multi=%d restarts=%u\n",r,card.bus_width,card.wide_result,card.multi_block_ok,card.restarts);
 CHECK(r==LEO_SD_OK&&card.bus_width==1U&&card.wide_result==LEO_SD_WIDE_MISMATCH&&card.multi_block_ok&&card.restarts==1&&S.width==1&&!host4());
 verify_reads();

 /* 13. 4-bit CRC error in the self-test (first CMD17, then first CMD18). */
 faults(0,0,0,0);S.wide_crc_cmd17=1;r=wide_boot();
 CHECK(r==LEO_SD_OK&&card.bus_width==1U&&card.wide_result==LEO_SD_WIDE_READ&&card.multi_block_ok&&card.restarts==1&&!card.faulted);
 verify_reads();
 faults(0,0,0,0);S.wide_crc_cmd18=1;r=wide_boot();
 printf("wide-crc: r=%d width=%u wide=%d err=%d status=%08x multi=%d restarts=%u\n",r,card.bus_width,card.wide_result,card.wide_error,card.wide_status,card.multi_block_ok,card.restarts);
 CHECK(r==LEO_SD_OK&&card.bus_width==1U&&card.wide_result==LEO_SD_WIDE_READ&&card.multi_block_ok&&card.restarts==1&&!card.faulted);
 verify_reads();

 /* 14. Blank card after the FAT start: the test data cannot prove four
  * lines, so nothing is attempted. */
 faults(0,0,0,0);S.blank=1;r=wide_boot();
 printf("blank: r=%d width=%u wide=%d multi=%d\n",r,card.bus_width,card.wide_result,card.multi_block_ok);
 CHECK(r==LEO_SD_OK&&card.bus_width==1U&&card.wide_result==LEO_SD_WIDE_TESTDATA&&card.multi_block_ok&&card.restarts==0&&S.n51==0U);

 /* 15. Runtime failures in 4-bit mode: CMD18, CMD17, CMD24. Each leaves
  * 4-bit (one restart), keeps CMD18 and serves the request. */
 faults(0,0,0,0);CHECK(wide_boot()==LEO_SD_OK&&card.bus_width==4U);
 S.wide_crc_cmd18=1;
 r=leo_sd_read_sectors(&card,5000,64,scr);
 for(unsigned k=0;k<64;++k)sector_bytes(5000+k,expect+512U*k);
 printf("wide runtime cmd18: r=%d width=%u wide=%d failures=%u multi=%d restarts=%u\n",r,card.bus_width,card.wide_result,card.multi_failures,card.multi_block_ok,card.restarts);
 CHECK(r==LEO_SD_OK&&!memcmp(scr,expect,64U*512U)&&card.bus_width==1U&&card.wide_result==LEO_SD_WIDE_RUNTIME&&
       card.multi_failures==1U&&card.multi_block_ok&&card.restarts==1&&!card.faulted&&S.width==1&&!host4());
 before=S.n18;verify_reads();CHECK(S.n18-before==6U);
 /* a later 1-bit CMD18 failure then behaves as before: singles only */
 S.stick_on_cmd18_fail=1;S.fail_cmd18_number=(int)S.n18+1;
 r=leo_sd_read_sectors(&card,5000,64,scr);
 for(unsigned k=0;k<64;++k)sector_bytes(5000+k,expect+512U*k);
 printf("then 1-bit cmd18 failure: r=%d multi=%d restarts=%u failures=%u faulted=%d\n",r,card.multi_block_ok,card.restarts,card.multi_failures,card.faulted);
 CHECK(r==LEO_SD_OK&&!memcmp(scr,expect,64U*512U)&&!card.multi_block_ok&&card.restarts==2&&!card.faulted);
 S.fail_cmd18_number=0;before=S.n18;verify_reads();CHECK(S.n18==before);

 faults(0,0,0,0);CHECK(wide_boot()==LEO_SD_OK&&card.bus_width==4U);
 S.wide_crc_cmd17=1;
 {uint8_t one[512],want[512];sector_bytes(777,want);r=leo_sd_read_sector(&card,777,one);
  printf("wide runtime cmd17: r=%d width=%u wide=%d multi=%d restarts=%u\n",r,card.bus_width,card.wide_result,card.multi_block_ok,card.restarts);
  CHECK(r==LEO_SD_OK&&!memcmp(one,want,512)&&card.bus_width==1U&&card.wide_result==LEO_SD_WIDE_RUNTIME&&card.multi_block_ok&&card.restarts==1&&!card.faulted);}
 verify_reads();

 faults(0,0,0,0);CHECK(wide_boot()==LEO_SD_OK&&card.bus_width==4U);
 S.wide_crc_write=1;write_check(9999);
 printf("wide runtime cmd24: width=%u wide=%d writes=%u/%u restarts=%u\n",card.bus_width,card.wide_result,card.write_completed,card.write_attempts,card.restarts);
 CHECK(card.bus_width==1U&&card.wide_result==LEO_SD_WIDE_RUNTIME&&card.write_attempts==2U&&card.write_completed==1U&&card.restarts==1&&card.multi_block_ok);
 verify_reads();

 /* 16. wide_enable off (leo_sd_wide=0): no ACMD51/ACMD6, bus untouched;
  * 1-bit writes as before. */
 faults(0,0,0,0);boot();
 CHECK(leo_sd_fast_setup(&card,ref,scr,16)==LEO_SD_OK&&card.multi_block_ok&&card.bus_width==1U&&
       card.wide_result==LEO_SD_WIDE_DISABLED&&S.n51==0U&&S.nacmd6==0U&&!host4()&&card.full_bursts==0U);
 write_check(4242);verify_reads();

 printf("ALL PASS\n");
 return 0;
}
