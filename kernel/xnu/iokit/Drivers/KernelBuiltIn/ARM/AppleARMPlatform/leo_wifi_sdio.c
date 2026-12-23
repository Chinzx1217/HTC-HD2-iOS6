/* HTC Leo SDCC1/BCM4329 first-stage probe. Numeric facts: pinned HTC Linux
 * board-htcleo-mmc.c, clock-wince.c, pmic.h, sbsdio.h, msm_sdcc.c.
 * Default probe performs read-only inventory. Explicit runtime APIs hold ARM
 * reset, wake SOCRAM and optionally verify image writes. No function2, ARM
 * flash or RF commands. The explicit boot API can release ARM and query
 * firmware over F2; neither default probe nor prepare/download selects it.
 * See tools/wifi-tests/README.md for provenance and limitations. */
#include "leo_wifi_sdio.h"
#include "leo_wifi_download.h"
#if defined(KERNEL)
#include <libkern/libkern.h>
#else
#include <stdio.h>
#endif
#define B(n) (1U<<(n))
#define TIMEOUT 1000000000ULL
#define R5_ERRORS 0xcb00U
#define ENUM_BASE 0x18000000U
#define INVENTORY_NS 2000000000ULL
/* Single SDCC1/radio owner across probes and persistent sessions. No waiting. */
static volatile uint32_t radio_lease;
struct probe {const struct leo_wifi_io *io;struct leo_wifi_report *r;uint32_t gate;int host;
 uint64_t runtime_start,runtime_limit;uint32_t runtime_arm,runtime_ram,runtime_sdio,ram_limit,runtime_window,operation_base;int runtime_active,runtime_window_valid;
 uint64_t boot_start;int boot_active,live_active,f2_last_write,tx_blocked;uint8_t tx_seq,tx_max,rx_seq,rx_seeded,rx_pending;
 uint64_t inventory_start;uint32_t current_base,ram_base,bridge_base,bus_base[2];int inventory_active;uint32_t host_clock,write_delay_us;uint8_t saved_bus_if;int bus_saved,clock_changed,common_funce_seen;};
static int budget(struct probe *p){return (p->inventory_active&&p->io->now_ns(p->io->cookie)-p->inventory_start>=INVENTORY_NS)||
 (p->runtime_active&&p->io->now_ns(p->io->cookie)-p->runtime_start>=p->runtime_limit)||
 (p->boot_active&&p->io->now_ns(p->io->cookie)-p->boot_start>=15000000000ULL);}
static int timeout_error(struct probe *p){return budget(p)?-16:-2;}
static uint32_t rd(struct probe *p,unsigned off){return p->io->read(p->io->cookie,off);}
static int wr(struct probe *p,unsigned off,uint32_t v){if(budget(p))return -16;p->io->write(p->io->cookie,off,v);return p->io->delay_us(p->io->cookie,p->write_delay_us)?0:-11;}
#define W(off,v) do{int e=wr(p,off,v);if(e)return e;}while(0)
static int delay(struct probe *p,uint32_t us){return p->io->delay_us(p->io->cookie,us)?0:-11;}
static int expired(struct probe *p,uint64_t start,uint32_t n){return budget(p)||n>=p->io->poll_bound||p->io->now_ns(p->io->cookie)-start>=TIMEOUT;}
static int rpc(struct probe *p,uint32_t cmd,uint32_t a,uint32_t b){return p->io->rpc(p->io->cookie,cmd,&a,&b,&p->r->rpc_status);}
static uint32_t cfg(unsigned pin,unsigned fn,unsigned out,unsigned pull,unsigned drive){return(pin<<4)|fn|(out<<14)|(pull<<15)|(drive<<17);}
static int cmd(struct probe *p,unsigned command,uint32_t arg,unsigned response,uint32_t *out){
 uint32_t status,n=0,flags=command|B(10);uint64_t start;
 p->r->command=command;
 W(0xc,0);
 W(0x38,B(0)|B(2)|B(6)|B(7)|B(23));
 if(response)flags|=B(6);if(response==2)flags|=B(11);if(command==53)flags|=B(12);
 W(8,arg);W(0xc,flags);start=p->io->now_ns(p->io->cookie);
 for(;;){
  if(budget(p))return -16;status=rd(p,0x34);p->r->status=status;
  if(status&B(2))return -2;
  if((status&B(0))&&response!=3)return -6;
  if(status&(response?(B(6)|(response==3?B(0):0)):B(7)))break;
  if(expired(p,start,++n))return timeout_error(p);
 }
 if(out&&response)*out=rd(p,0x14);
 if(response==2){start=p->io->now_ns(p->io->cookie);n=0;
  while(!(rd(p,0x34)&B(23)))if(expired(p,start,++n))return timeout_error(p);
 }
 return 0;
}
static int direct(struct probe *p,unsigned fn,uint32_t addr,int write,uint8_t *v){
 uint32_t response;int r;
 if(fn>1||addr>0x1ffff||!v)return -1;
 r=cmd(p,52,(write?B(31):0)|(fn<<28)|(addr<<9)|(write?*v:0),1,&response);
 if(r)return r;if(response&R5_ERRORS)return -8;if(!write)*v=(uint8_t)response;return 0;
}
static int get(struct probe *p,unsigned fn,uint32_t addr,uint8_t *v){return direct(p,fn,addr,0,v);}
static int put(struct probe *p,unsigned fn,uint32_t addr,uint8_t v){return direct(p,fn,addr,1,&v);}
static int pointer(struct probe *p,uint32_t addr,uint32_t *out){unsigned i;uint8_t v;int r;*out=0;for(i=0;i<3;i++){r=get(p,0,addr+i,&v);if(r)return r;*out|=(uint32_t)v<<(8*i);}return 0;}
static int cis(struct probe *p,uint32_t addr,int function){
 uint32_t used=0;uint8_t id,len,v[4];unsigned i;int r,found=0;
 if(!addr||addr>0x1ffffU-2)return -8;
 while(used<256U&&addr<=0x1ffffU){
  r=get(p,0,addr++,&id);if(r)return r;++used;
  if(id==255)return found?0:-8;if(id==0)continue;
  if(addr>0x1ffffU)return -8;r=get(p,0,addr++,&len);if(r)return r;++used;
  if(len>256U-used||addr>0x20000U-len)return -8;
  if(!function&&id==0x20){if(len!=4)return -8;for(i=0;i<4;i++){r=get(p,0,addr+i,&v[i]);if(r)return r;}
   p->r->vendor=v[0]|((uint32_t)v[1]<<8);p->r->device=v[2]|((uint32_t)v[3]<<8);found=1;
  }
  if(!function&&id==0x22){
   /* SDIO common FUNCE type0 byte3, pinned sdio_cis.c116-127.
    * Other common FUNCE types remain opaque. Missing/invalid speed cannot
    * authorize an operational clock; default read-only probe still works. */
   if(!len)return -8;r=get(p,0,addr,&v[0]);if(r)return r;
   if(v[0]==0){
    static const uint32_t unit[8]={10000,100000,1000000,10000000,0,0,0,0};
    static const uint8_t value[16]={0,10,12,13,15,20,25,30,35,40,45,50,55,60,70,80};
    if(len<4)return -8;r=get(p,0,addr+3,&v[3]);if(r)return r;
    if(p->common_funce_seen)return -8; /* includes invalid/zero first tuple */
    p->common_funce_seen=1;
    p->r->cis_max_dtr=(v[3]&0x80U)?0:unit[v[3]&7U]*value[(v[3]>>3)&15U];
   }
  }
  if(function&&id==0x22){
   if(len<14)return -8;r=get(p,0,addr,&v[0]);if(r)return r;if(v[0]!=1)return -8;
   r=get(p,0,addr+12,&v[0]);if(r)return r;r=get(p,0,addr+13,&v[1]);if(r)return r;
   {uint32_t maximum=v[0]|((uint32_t)v[1]<<8);if(!maximum||maximum>2048)return -8;
    if(function==2)p->r->boot.f2_maxblock=maximum;else p->r->f1maxblock=maximum;}found=1;
  }
  addr+=len;used+=len;
 }
 return -8;
}
/* Pinned DHD window bytes are address bits15:8,23:16,31:24. Only
 * explicitly selected, aligned register locations are exposed to this probe. */
static int bp_word(struct probe *p,uint32_t address,uint32_t *word){
 uint32_t response,n=0,off=address&0xfffU;uint64_t start;int r;unsigned i;
 if(!word||(address&3U))return -15;
 if(address!=ENUM_BASE&&!(p->inventory_active&&
    ((address==(p->current_base+0xffcU)||address==(p->current_base+0xf98U))||
     (p->ram_base&&address==p->ram_base)||
     (p->bridge_base==p->current_base&&p->bridge_base&&
      (address==p->bridge_base+0xf70U||address==p->bridge_base+0xf9cU)))))return -15;
 if(address<ENUM_BASE||address>=ENUM_BASE+0x100000U)return -15;
 if(off!=0&&off!=0xffcU&&off!=0xf98U&&off!=0xf70U&&off!=0xf9cU)return -15;
 if(p->inventory_active){if(budget(p)||p->r->inventory_reads>=64U)return -16;++p->r->inventory_reads;}
 for(i=0;i<3;i++){uint8_t v=(uint8_t)(address>>(8U*(i+1U)));if(i==0)v&=0x80U;
  r=put(p,1,0x1000a+i,v);if(r)return r;}
 W(0x2c,0);
 if(rd(p,0x34)&(B(11)|B(12)|B(13)|B(21)))return -7;
 W(0x38,0x07c007ff);W(0x24,0x00ffffff);W(0x28,4);W(0x2c,1U|2U|(4U<<4));
 r=cmd(p,53,(1U<<28)|B(26)|(((address&0x7fffU)|0x8000U)<<9)|4U,1,&response);if(r)goto out;
 if(response&R5_ERRORS){r=-8;goto out;}start=p->io->now_ns(p->io->cookie);n=0;
 for(;;){uint32_t st;if(budget(p)){r=-16;goto out;}st=rd(p,0x34);p->r->status=st;
  if(st&(B(1)|B(3)|B(4)|B(5))){r=-7;goto out;}
  if(st&B(21)){*word=rd(p,0x80);break;}
  if(st&B(8)){r=-9;goto out;}if(expired(p,start,++n)){r=timeout_error(p);goto out;}
 }
 start=p->io->now_ns(p->io->cookie);n=0;
 for(;;){uint32_t st;if(budget(p)){r=-16;goto out;}st=rd(p,0x34);p->r->status=st;
  if(st&(B(1)|B(3)|B(4)|B(5))){r=-7;goto out;}
  if(st&B(21)){r=-9;goto out;}
  if(st&B(8)){if(rd(p,0x30)!=0){r=-9;goto out;}break;}
  if(expired(p,start,++n)){r=timeout_error(p);goto out;}
 }
 out:{/* DATACTRL must stop even if the optional phase budget expired. */
  int active=p->inventory_active,e;p->inventory_active=0;e=wr(p,0x2c,0);p->inventory_active=active;return r?r:e;}
}
static int chip(struct probe *p){
 uint32_t n=0,word=0;uint64_t start;int r;uint8_t v;
 r=put(p,1,0x1000e,0x28);if(r)return r;r=get(p,1,0x1000e,&v);if(r)return r;
 if((v&~0xc0U)!=0x28U)return -8;start=p->io->now_ns(p->io->cookie);
 while(!(v&0xc0U)){if(expired(p,start,++n))return -2;r=get(p,1,0x1000e,&v);if(r)return r;if((r=delay(p,1000)))return r;}
 p->r->alp=v;r=put(p,1,0x1000e,0x21);if(r)return r;if((r=delay(p,65)))return r;
 r=bp_word(p,ENUM_BASE,&word);if(r)return r;p->r->chipid=word;
 return (word&0xffffU)==0x4329U&&((word>>24)&15U)?0:-8;
}
/* Linux switches from identification to card-capped bus timing before the
 * function driver downloads firmware. Use only source-backed non-HS rates:
 * clock-wince.c SDC1_CLK -> firmware66/SEC_SEL_SPEED58, and CCCR_IF width2
 * then host WIDEBUS2<<10 (sdio.c145-173/msm_sdcc.c1128-1147).
 * No SDCC2, global clock field or SDIO high-speed bit is changed here. */
static int runtime_bus_profile(struct probe *p){
 static const uint32_t hz[7]={25000000U,20000000U,15000000U,10000000U,5000000U,400000U,144000U};
 static const uint32_t selector[7]={7,6,5,4,3,2,1};
 uint32_t i,rate=p->r->cis_max_dtr;uint8_t control,check;int e;
 if(!rate||((p->r->caps&0x40U)&&!(p->r->caps&0x80U)))return -8;
 for(i=0;i<7;i++)if(hz[i]<=rate)break;if(i==7)return -8;
 e=get(p,0,7,&control);if(e)return e;
 /* Discovery used a one-bit host; an already-wide card is inconsistent. */
 if(control&3U)return -8;
 p->saved_bus_if=control;p->bus_saved=1;p->host_clock=rd(p,4);
 p->clock_changed=1;e=rpc(p,58,66,selector[i]);if(e)return e;
 p->r->bus_requested_hz=hz[i];
 e=put(p,0,7,(control&~3U)|2U);if(e)return e;
 e=get(p,0,7,&check);if(e)return e;if(check!=((control&~3U)|2U))return -8;
 e=wr(p,4,(p->host_clock&~(3U<<10))|(2U<<10));if(e)return e;
 if(rd(p,4)!=((p->host_clock&~(3U<<10))|(2U<<10)))return -8;
 /* Pinned msm_sdcc.c:225-230 requires three SDCC clock cycles after a
  * register write: 1 + floor(3e6/rate) microseconds. Keep the conservative
  * identification delay until clock RPC, card width and host readback pass.
  * A 50us spin at25MHz wastes CPU and can exhaust the whole upload budget. */
 p->write_delay_us=1U+3000000U/hz[i];
 p->r->bus_width=4;p->r->bus_profile_valid=1;return 0;
}
static int ram_size(uint32_t rev,uint32_t info,uint32_t *out){
 uint32_t nb=(info&0xf0U)>>4,bsz=info&15U,lss=(info&0xf00000U)>>20;uint64_t size;
 if(rev==0)size=1ULL<<(16U+bsz);
 else if(rev<3)size=(1ULL<<(14U+bsz))*nb;
 else {if(lss&&!nb)return -15;size=(1ULL<<(14U+bsz))*(nb-(lss?1U:0U));if(lss)size+=1ULL<<(13U+lss);}
 if(!size||size>UINT32_MAX)return -15;*out=(uint32_t)size;return 0;
}
/* Pinned sbutils.c _sb_scan: two bus levels, contiguous cores per bus,
 * root CHIPID count includes children. Only validated discovered ranges become
 * selected cores; OCP register access is enabled only after a BCM OCP ID. */
static int core_base_valid(uint32_t base){return base>=ENUM_BASE&&base<=ENUM_BASE+0xff000U&&!(base&0xfffU);}
static int scan_bus(struct probe *p,uint32_t base,uint32_t count,unsigned depth){
 struct leo_wifi_report *r=p->r;uint32_t i,j,limit=count;int e;
 if(depth>=2U)return -14;
 if(!count||count>r->advertised_cores-r->core_count||!core_base_valid(base)||
    count-1U>(ENUM_BASE+0xff000U-base)/0x1000U)return -15;
 p->bus_base[depth]=base;
 /* Reject overlapping/looped buses before enabling any child register read. */
 for(i=0;i<count;i++)for(j=0;j<r->core_count;j++)
  if(base+i*0x1000U==r->cores[j].base)return -15;
 for(i=0;i<limit;i++){
  struct leo_wifi_core *c;uint32_t index=r->core_count,child_base,child_count,before;
  if(index>=r->advertised_cores)return -15;
  for(j=0;j<index;j++)if(base+i*0x1000U==r->cores[j].base)return -15;
  c=&r->cores[index];c->base=base+i*0x1000U;p->current_base=c->base;p->bridge_base=0;
  e=bp_word(p,c->base+0xffcU,&c->id_high);if(e)return e;c->valid=1;
  c->id=(c->id_high&0x8ff0U)>>4;c->revision=((c->id_high&0x7000U)>>8)|(c->id_high&15U);
  if((c->id_high>>16)!=0x4243U)return -15;
  if(c->id<0x800U||c->id>0x834U)return -14;
  if(!index&&(c->id!=0x800U||(c->revision!=4U&&c->revision<6U)))return -14;
  if(index&&c->id==0x800U)return -15;
  e=bp_word(p,c->base+0xf98U,&c->tm_state_low);if(e)return e;c->valid|=2U;r->core_count++;
  if(c->id!=0x830U)continue;
  p->bridge_base=c->base;
  e=bp_word(p,c->base+0xf70U,&c->bridge_admatch1);if(e)return e;c->bridge_valid|=1U;
  e=bp_word(p,c->base+0xf9cU,&c->bridge_tmhigh);if(e)return e;c->bridge_valid|=2U;
  /* Low twelve ADMATCH bits describe the match; Linux masks them off. */
  if((c->bridge_admatch1&0xfff00000U)!=ENUM_BASE)return -15;
  child_base=c->bridge_admatch1&0xfffff000U;child_count=(c->bridge_tmhigh>>16)&15U;
  if(!child_count||child_count>r->advertised_cores)return -15;
  /* The physical child OCP points back to its parent bus (Linux _sb_scan
   * skips already enumerated bus bases). Only strict active ancestors qualify:
   * no recursive read, new whitelist range or core-count charge is performed.
   * A self-loop or an arbitrary previously seen core remains invalid. */
  for(j=0;j<depth;j++)if(child_base==p->bus_base[j])break;
  if(j<depth)continue;
  if(child_count>r->advertised_cores-r->core_count)return -15;
  before=r->core_count;e=scan_bus(p,child_base,child_count,depth+1U);if(e)return e;
  if(!depth){uint32_t visited=r->core_count-before;if(visited>limit-i-1U)return -15;limit-=visited;}
 }
 return 0;
}
static int inventory(struct probe *p){
 struct leo_wifi_report *r=p->r;unsigned i;uint32_t arms=0,rams=0,sdios=0,ram_index=0;int e;
 r->inventory_attempted=1;r->chip_revision=(r->chipid>>16)&15U;r->chip_package=(r->chipid>>20)&15U;
 r->advertised_cores=(r->chipid>>24)&15U;r->soc_type=r->chipid>>28;
 if(r->soc_type||!r->advertised_cores||r->advertised_cores>LEO_WIFI_CORE_MAX)return -14;
 e=scan_bus(p,ENUM_BASE,r->advertised_cores,0);if(e)return e;
 if(r->core_count!=r->advertised_cores)return -15;
 for(i=0;i<r->core_count;i++){
  struct leo_wifi_core *c=&r->cores[i];
  if(c->id==0x825U||c->id==0x82aU)arms++;
  if(c->id==0x829U||c->id==0x80dU)sdios++;
  if(c->id==0x80eU){rams++;ram_index=i;}
 }
 if(arms!=1||sdios!=1||rams!=1)return -15;
 /* Unlike si_socram_size(), this diagnostic never resets a down core. */
 if((r->cores[ram_index].tm_state_low&0x10007U)!=0x10000U)return 0;
 p->ram_base=r->cores[ram_index].base;p->current_base=p->ram_base;
 e=bp_word(p,p->ram_base+0xf98U,&r->cores[ram_index].tm_state_low);if(e)return e;
 if((r->cores[ram_index].tm_state_low&0x10007U)!=0x10000U)return 0;
 e=bp_word(p,p->ram_base,&r->ram_coreinfo);if(e)return e;
 r->ram_coreinfo_valid=1;e=ram_size(r->cores[ram_index].revision,r->ram_coreinfo,&r->ram_size);if(e)return e;
 r->ram_known=1;return 0;
}

/* Runtime transport is private to an explicit probe. It accepts only the
 * discovered ARM/SOCRAM control registers, or measured RAM after preparation.
 * Pinned msm_sdcc.c PIO and the already proven leo_sdcc.c TX contract: byte
 * count in DATACTRL, DATAEND+count0+empty TX FIFO, no DMA/read-pending. */
static int runtime_transfer(struct probe *p,uint32_t address,uint8_t *bytes,uint32_t count,int write,int memory){
 uint32_t response,status,n=0,done=0,fn=memory==2?2U:1U;uint64_t start;unsigned i;int e=0,stop;
 if(!p->runtime_active||!bytes||!count||(count&3U)||(address&3U)||count>508U||count>(fn==2?p->r->boot.f2_maxblock:p->r->f1maxblock)||
    (address&0x7fffU)+count>0x8000U)return -15;
 if(memory==2){if((!p->boot_active&&!p->live_active)||!p->r->boot.f2_ready||address||count%64U)return -15;p->f2_last_write=write;}
 else if(memory){if(!p->ram_limit||address>=p->ram_limit||count>p->ram_limit-address)return -15;}
 else {
  uint32_t base=address&~0xfffU,off=address&0xfffU;
  if(base==p->runtime_sdio&&base){
   if(count!=4U||(off!=0x20U&&off!=0x24U&&off!=0x40U&&off!=0x48U&&off!=0x4cU)||(write&&off==0x4cU))return -15;
  }else if(count!=4U||(base!=p->runtime_arm&&base!=p->runtime_ram)||
     (off!=0xf98U&&off!=0xf9cU&&off!=0xf90U&&off!=0xff8U&&!(base==p->runtime_ram&&off==0))||
     (write&&(off==0xff8U||off==0)))return -15;
 }
 if(budget(p)||p->r->runtime.operations-p->operation_base>=65536U)return -16;
 ++p->r->runtime.operations;p->r->runtime.address=address;
 if(fn==1&&(!p->runtime_window_valid||p->runtime_window!=(address&~0x7fffU))){
  p->runtime_window_valid=0;
  for(i=0;i<3;i++){uint8_t v=(uint8_t)(address>>(8U*(i+1U)));if(!i)v&=0x80U;e=put(p,1,0x1000aU+i,v);if(e)return e;}
  p->runtime_window=address&~0x7fffU;p->runtime_window_valid=1;
 }
 e=wr(p,0x2c,0);if(e)goto out;
 status=rd(p,0x34);p->r->status=status;
 if(status&(B(11)|B(12)|B(13)|B(20)|B(21))){e=-7;goto out;}
 e=wr(p,0x38,0x07c007ffU);if(e)goto out;
 e=wr(p,0x24,0x00ffffffU);if(e)goto out;
 e=wr(p,0x28,count);if(e)goto out;
 e=wr(p,0x2c,(count<<4)|1U|(write?0U:2U));if(e)goto out;
 e=cmd(p,53,(write?B(31):0)|(fn<<28)|(fn==1?B(26):0)|(((address&0x7fffU)|0x8000U)<<9)|count,1,&response);if(e)goto out;
 if(response&R5_ERRORS){e=-8;goto out;}
 start=p->io->now_ns(p->io->cookie);
 for(;;){
  uint32_t word;
  if(budget(p)){e=-16;break;}
  status=rd(p,0x34);p->r->status=status;
  if(status&(B(0)|B(1)|B(2)|B(3)|B(4)|B(5))){e=-7;break;}
  if(!write&&(status&B(21))){
   if(done==count){e=-9;break;}
   word=rd(p,0x80);for(i=0;i<4;i++)bytes[done+i]=(uint8_t)(word>>(i*8));done+=4U;n=0;
  }else if(status&B(8)){
   if(done!=count||rd(p,0x30)!=0U){e=-9;break;}
   /* DATAEND plus every submitted byte and DATACNT0 is the completion
    * contract (pinned msm_sdcc.c:985-1013). TXFIFOEMPTY is a refill hint:
    * physical Leo can report0x540 at completion without this live flag.
    * Still reject residual TX data, any short transfer and hardware error;
    * firmware/NVRAM also require independent complete byte-for-byte readback. */
   if(write&&(status&B(20))){e=-9;break;}
   break;
  }else if(write&&(status&(B(14)|B(18)))&&!(status&B(16))&&done<count){
   word=0;for(i=0;i<4;i++)word|=(uint32_t)bytes[done+i]<<(i*8);
   /* FIFO writes do not require the register-programming settle delay. */
   p->io->write(p->io->cookie,0x80,word);done+=4U;n=0;
  }
  if(expired(p,start,++n)){e=timeout_error(p);break;}
 }
 out:
 /* Optional deadline or transport failure never skips controller shutdown. */
 {int active=p->runtime_active;p->runtime_active=0;stop=wr(p,0x2c,0);p->runtime_active=active;}
 if(stop&&!p->r->runtime.cleanup_result)p->r->runtime.cleanup_result=stop;
 if(!e)e=stop;
 if(e)p->runtime_window_valid=0;
 return e;
}
static int runtime_word(struct probe *p,uint32_t base,uint32_t off,uint32_t *word,int write){
 uint8_t b[4];unsigned i;int e;
 if(write)for(i=0;i<4;i++)b[i]=(uint8_t)(*word>>(i*8));
 e=runtime_transfer(p,base+off,b,4,write,0);if(e)return e;
 if(write)++p->r->runtime.writes;
 else {*word=0;for(i=0;i<4;i++)*word|=(uint32_t)b[i]<<(i*8);}
 return 0;
}
static int core_read(struct probe *p,uint32_t base,uint32_t off,uint32_t *word){return runtime_word(p,base,off,word,0);}
static int core_write(struct probe *p,uint32_t base,uint32_t off,uint32_t word){return runtime_word(p,base,off,&word,1);}
static int core_wait_clear(struct probe *p,uint32_t base,uint32_t off,uint32_t mask){
 uint64_t start=p->io->now_ns(p->io->cookie);uint32_t value,n;int e;
 for(n=0;n<100U;n++){
  e=core_read(p,base,off,&value);if(e)return e;if(!(value&mask))return 0;
  if(p->io->now_ns(p->io->cookie)-start>=100000000ULL)return -2;
  e=delay(p,1U);if(e)return e;
 }
 return -2;
}
/* Independently implemented bounded Sonics sequence from sbutils.c:748-854.
 * Unlike Linux's logging-only busy timeout, any unquiesced target/initiator
 * fails closed before asserting reset or touching the next core. */
static int core_disable(struct probe *p,uint32_t base){
 uint32_t low,id,im;int e;
 e=core_read(p,base,0xf98U,&low);if(e)return e;
 if(low&1U)return 0;
 if(low&0x10000U){
  e=core_write(p,base,0xf98U,low|2U);if(e)return e;
  e=core_read(p,base,0xf98U,&low);if(e)return e;
  if(!(low&2U))return -15;
  e=delay(p,1U);if(e)return e;
  e=core_wait_clear(p,base,0xf9cU,4U);if(e)return e;
  e=core_read(p,base,0xff8U,&id);if(e)return e;
  if(id&0x80U){
   e=core_read(p,base,0xf90U,&im);if(e)return e;
   e=core_write(p,base,0xf90U,im|0x02000000U);if(e)return e;
   e=core_read(p,base,0xf90U,&im);if(e)return e;
   if(!(im&0x02000000U))return -15;
   e=delay(p,1U);if(e)return e;
   e=core_wait_clear(p,base,0xf90U,0x01800000U);if(e)return e;
  }
  e=core_write(p,base,0xf98U,0x30003U);if(e)return e;
  e=core_read(p,base,0xf98U,&low);if(e)return e;
  if(low!=0x30003U)return -15;
  e=delay(p,10U);if(e)return e;
  if(id&0x80U){
   e=core_read(p,base,0xf90U,&im);if(e)return e;
   e=core_write(p,base,0xf90U,im&~0x02000000U);if(e)return e;
  }
 }
 e=core_write(p,base,0xf98U,3U);if(e)return e;
 e=delay(p,1U);if(e)return e;
 e=core_read(p,base,0xf98U,&low);if(e)return e;
 return low==3U?0:-15;
}
static int core_reset(struct probe *p,uint32_t base){
 uint32_t low,high,im;int e;
 e=core_disable(p,base);if(e)return e;
 e=core_write(p,base,0xf98U,0x30001U);if(e)return e;
 e=core_read(p,base,0xf98U,&low);if(e)return e;if(low!=0x30001U)return -15;
 e=delay(p,1U);if(e)return e;
 e=core_read(p,base,0xf9cU,&high);if(e)return e;
 if(high&1U){e=core_write(p,base,0xf9cU,0);if(e)return e;}
 e=core_read(p,base,0xf90U,&im);if(e)return e;
 if(im&0x60000U){e=core_write(p,base,0xf90U,im&~0x60000U);if(e)return e;}
 e=core_write(p,base,0xf98U,0x30000U);if(e)return e;
 e=core_read(p,base,0xf98U,&low);if(e)return e;if(low!=0x30000U)return -15;
 e=delay(p,1U);if(e)return e;
 e=core_write(p,base,0xf98U,0x10000U);if(e)return e;
 e=core_read(p,base,0xf98U,&low);if(e)return e;if(low!=0x10000U)return -15;
 return delay(p,1U);
}
static int runtime_states(struct probe *p){
 int e=core_read(p,p->runtime_arm,0xf98U,&p->r->runtime.arm_state);if(e)return e;
 if(!(p->r->runtime.arm_state&1U))return -15;
 e=core_read(p,p->runtime_ram,0xf98U,&p->r->runtime.ram_state);if(e)return e;
 return (p->r->runtime.ram_state&0x10007U)==0x10000U?0:-15;
}
static int runtime_prepare(struct probe *p){
 unsigned i,ram_index=0;uint32_t arms=0,rams=0;int e;struct leo_wifi_report *r=p->r;
 /* Only the complete successful inventory obtained in this same live probe
  * can populate these private capabilities. No stale caller report is used. */
 if(r->inventory_result||r->core_count!=r->advertised_cores||!r->core_count)return -15;
 for(i=0;i<r->core_count;i++){
  if(r->cores[i].id==0x825U||r->cores[i].id==0x82aU){arms++;p->runtime_arm=r->cores[i].base;}
  if(r->cores[i].id==0x80eU){rams++;ram_index=i;p->runtime_ram=r->cores[i].base;}
  if(r->cores[i].id==0x829U||r->cores[i].id==0x80dU)p->runtime_sdio=r->cores[i].base;
 }
 if(arms!=1U||rams!=1U)return -15;
 r->runtime.attempted=1;r->runtime.stage=1;
 e=core_disable(p,p->runtime_arm);if(e)return e;
 e=core_read(p,p->runtime_arm,0xf98U,&r->runtime.arm_state);if(e)return e;
 if(!(r->runtime.arm_state&1U))return -15;
 r->runtime.stage=2;e=core_reset(p,p->runtime_ram);if(e)return e;
 e=runtime_states(p);if(e)return e;
 r->runtime.stage=3;e=core_read(p,p->runtime_ram,0,&r->runtime.ram_coreinfo);if(e)return e;
 r->runtime.ram_coreinfo_valid=1;e=ram_size(r->cores[ram_index].revision,r->runtime.ram_coreinfo,&r->runtime.ram_size);if(e)return e;
 if(r->runtime.ram_size>=ENUM_BASE||(r->runtime.ram_size&3U))return -15;
 e=runtime_states(p);if(e)return e;
 p->ram_limit=r->runtime.ram_size;r->runtime.stage=4;return 0;
}

static int memory_verified(struct probe *p,uint32_t address,const uint8_t *bytes,uint32_t count){
 uint8_t sent[508],received[508];uint32_t i;int e;
 if(count>sizeof(sent))return -15;
 e=runtime_states(p);if(e)return e;
 for(i=0;i<count;i++)sent[i]=bytes[i];
 e=runtime_transfer(p,address,sent,count,1,1);if(e)return e;
 e=runtime_states(p);if(e)return e;
 e=runtime_transfer(p,address,received,count,0,1);if(e)return e;
 for(i=0;i<count;i++)if(received[i]!=bytes[i])return -17;
 return 0;
}
static int runtime_download(struct probe *p,const struct leo_wifi_firmware *f){
 struct leo_wifi_download_layout layout;struct leo_wifi_download_span span;
 struct leo_wifi_report live=*p->r;uint8_t bytes[508];uint32_t i,region,offset;int e;
 if(!f||!f->image||!f->image_size||!f->nvram)return -1;
 /* The planner is fed a new live snapshot after successful core preparation.
  * Original inventory observations remain intact in the published report. */
 live.result=0;live.ram_known=1;live.ram_size=p->ram_limit;
 live.ram_coreinfo=p->r->runtime.ram_coreinfo;live.ram_coreinfo_valid=p->r->runtime.ram_coreinfo_valid;
 for(i=0;i<live.core_count;i++){
  if(live.cores[i].base==p->runtime_arm)live.cores[i].tm_state_low=p->r->runtime.arm_state;
  if(live.cores[i].base==p->runtime_ram)live.cores[i].tm_state_low=p->r->runtime.ram_state;
 }
 e=leo_wifi_download_plan(&live,f->image_size,f->nvram,f->nvram_size,f->mac,&layout);if(e)return e;
 e=runtime_states(p);if(e)return e;
 /* First remove any inherited length token, and verify that invalidation,
  * before any image byte. No failed/partial image is deliberately committed. */
 p->r->runtime.stage=5;for(i=0;i<4;i++)bytes[i]=0;
 e=memory_verified(p,layout.token_address,bytes,4);if(e)return e;
 p->r->runtime.token_invalidated=1;
 for(region=LEO_WIFI_DOWNLOAD_FIRMWARE;region<=LEO_WIFI_DOWNLOAD_TOKEN;region++){
  p->r->runtime.stage=5U+region;offset=0;
  while((e=leo_wifi_download_segment(&layout,region,offset,&span))>0){
   for(i=0;i<span.length;i++){
    if(region==LEO_WIFI_DOWNLOAD_FIRMWARE)bytes[i]=f->image[offset+i];
    else if(region==LEO_WIFI_DOWNLOAD_NVRAM)bytes[i]=offset+i<f->nvram_size?f->nvram[offset+i]:0;
    else bytes[i]=(uint8_t)(layout.length_token>>(8U*i));
   }
   e=memory_verified(p,span.address,bytes,span.length);if(e)return e;
   offset+=span.length;
   if(region==LEO_WIFI_DOWNLOAD_FIRMWARE)p->r->runtime.firmware_verified=offset;
   else if(region==LEO_WIFI_DOWNLOAD_NVRAM)p->r->runtime.nvram_verified=offset;
  }
  if(e<0)return e;
 }
 e=runtime_states(p);if(e)return e;
 p->r->runtime.token_verified=1;p->r->runtime.stage=9;return 0;
}

/* Pinned Leo Makefile selects firstread=64 and SDALIGN=64. F2 transfers
 * are fixed-address four-byte FIFO accesses; no association/data TX commands. */
static uint32_t load_le32(const uint8_t *b){return b[0]|((uint32_t)b[1]<<8)|((uint32_t)b[2]<<16)|((uint32_t)b[3]<<24);}
static void save_le32(uint8_t *b,uint32_t v){unsigned i;for(i=0;i<4;i++)b[i]=(uint8_t)(v>>(i*8));}
static int fifo_bytes(struct probe *p,uint8_t *bytes,uint32_t count,int write){
 uint32_t at=0,limit=p->r->boot.f2_maxblock&~63U;int e;
 if(limit>448U)limit=448U;if(!limit||!count||(count&63U))return -15;
 while(at<count){uint32_t n=count-at;if(n>limit)n=limit;
  e=runtime_transfer(p,0,bytes+at,n,write,2);if(e)return e;at+=n;
 }return 0;
}
/* 1 complete bounded frame; 0 no pending frame; negative transport/protocol.
 * Control is accepted only on channel0. Events/data are drained for credits,
 * never delivered as networking. Aggregation and unknown flags fail closed. */
static int boot_frame(struct probe *p,uint8_t bytes[2048],uint32_t *length,uint32_t *offset,unsigned *channel){
 uint32_t st,mail,ack,n,len,check;uint8_t seq,maximum,delta;int e;
 e=core_read(p,p->runtime_sdio,0x20,&st);if(e)return e;
 /* I_HMB_FRAME_IND is acknowledged below, but that does not finish a
  * receive burst. Pinned Linux dhdsdio_dpc keeps it pending across frame
  * limits until readframes observes the zero hardware header. Retain that
  * work through control replies and short event/data poll slices too. */
 if(st&0x40U)p->rx_pending=1;
 p->tx_blocked=(st&0x10U)!=0;
 if(st&0x0000ff00U)return -18;
 ack=st&0x200000f0U;if(ack){e=core_write(p,p->runtime_sdio,0x20,ack);if(e)return e;}
 if(st&0x80U){
  e=core_read(p,p->runtime_sdio,0x4c,&mail);if(e)return e;p->r->boot.mailbox=mail;
  e=core_write(p,p->runtime_sdio,0x40,2U);if(e)return e;
  if(mail&0xaU){p->r->boot.protocol=(mail>>16)&255U;if(p->r->boot.protocol!=4U)return -18;}
 }
 if(!p->rx_pending)return 0;
 e=fifo_bytes(p,bytes,64U,0);if(e)return e;
 len=bytes[0]|((uint32_t)bytes[1]<<8);check=bytes[2]|((uint32_t)bytes[3]<<8);
 if(!(len|check)){p->rx_pending=0;return 0;}
 if((len^check)!=0xffffU||len<12U||len>2048U||bytes[7]<12U||bytes[7]>len||(bytes[5]&0xf0U))return -18;
 *channel=bytes[5]&15U;if(*channel>2U)return -18;
 n=len>64U?((len-64U+63U)&~63U):0;
 if(n){e=fifo_bytes(p,bytes+64U,n,0);if(e)return e;}
 seq=bytes[4];if(p->rx_seeded&&seq!=p->rx_seq)return -18;
 p->rx_seq=(uint8_t)(seq+1U);p->rx_seeded=1;
 maximum=bytes[9];delta=(uint8_t)(maximum-p->tx_seq);if(delta>64U)return -18;p->tx_max=maximum;
 ++p->r->boot.rx_frames;*length=len;*offset=bytes[7];return 1;
}
static int boot_wait_credit(struct probe *p){
 uint8_t bytes[2048];uint32_t len,off,n;unsigned channel;int e;
 for(n=0;n<2000U;n++){
  e=boot_frame(p,bytes,&len,&off,&channel);if(e<0)return e;
  if(p->r->boot.protocol==4U&&!p->tx_blocked&&(uint8_t)(p->tx_max-p->tx_seq)>0U&&
     (uint8_t)(p->tx_max-p->tx_seq)<=64U)return 0;
  e=delay(p,1000U);if(e)return e;
 }return -2;
}
static int boot_query(struct probe *p,const char *name,uint32_t name_bytes,uint32_t capacity,uint8_t *out,uint32_t *size){
 uint8_t tx[320],rx[2048];uint32_t logical=28U+capacity,padded=(logical+63U)&~63U,i,len,off,flags,returned,n,id;
 unsigned channel;int e;
 if(capacity>256U||name_bytes>capacity||padded>sizeof(tx))return -1;
 e=boot_wait_credit(p);if(e)return e;
 for(i=0;i<padded;i++)tx[i]=0;
 tx[0]=(uint8_t)logical;tx[1]=(uint8_t)(logical>>8);tx[2]=(uint8_t)~logical;tx[3]=(uint8_t)(~logical>>8);
 tx[4]=p->tx_seq;tx[7]=12;
 id=++p->r->boot.cdc_request;save_le32(tx+12,262U);save_le32(tx+16,capacity);save_le32(tx+20,id<<16);
 for(i=0;i<name_bytes;i++)tx[28U+i]=(uint8_t)name[i];
 e=fifo_bytes(p,tx,padded,1);if(e)return e;p->tx_seq=(uint8_t)(p->tx_seq+1U);++p->r->boot.tx_frames;
 for(n=0;n<2000U;n++){
  e=boot_frame(p,rx,&len,&off,&channel);if(e<0)return e;
  if(e&&channel==0U){
   if(len-off<16U)return -18;
   flags=load_le32(rx+off+8U);
   if((flags>>16)!=id)continue;
   if(load_le32(rx+off)!=262U||(flags&0xfffeU))return -18;
   p->r->boot.cdc_status=load_le32(rx+off+12U);
   if((flags&1U)||p->r->boot.cdc_status)return -19;
   returned=load_le32(rx+off+4U);
   if(returned>capacity||returned>len-off-16U)return -18;
   for(i=0;i<returned;i++)out[i]=rx[off+16U+i];*size=returned;return 0;
  }
  e=delay(p,1000U);if(e)return e;
 }return -2;
}
static int runtime_boot(struct probe *p,const struct leo_wifi_firmware *f,unsigned policy){
 struct leo_wifi_boot_report *b=&p->r->boot;uint8_t v,out[256];uint32_t n,size,low;unsigned i;int e;
 /* Pinned dhdsdio_probe initializes tx_seq=255, tx_max=0: one
  * protocol bootstrap credit; all later credit comes from received headers. */
 p->tx_seq=255U;p->tx_max=0;
 b->attempted=1;b->stage=10;b->mac_policy=policy;for(i=0;i<6;i++)b->configured_mac[i]=f->mac[i];
 e=pointer(p,0x209U,&b->f2_cis);if(e)return e;e=cis(p,b->f2_cis,2);if(e)return e;
 if(b->f2_maxblock<64U)return -14;
 e=runtime_states(p);if(e)return e;
 e=core_write(p,p->runtime_sdio,0x20,0xffffffffU);if(e)return e;
 b->arm_release_attempted=1;e=core_reset(p,p->runtime_arm);if(e)return e;
 e=core_read(p,p->runtime_arm,0xf98U,&low);if(e)return e;
 if((low&0x10007U)!=0x10000U)return -15;b->arm_released=1;
 b->stage=11;e=put(p,1,0x1000e,0x10);if(e)return e;
 for(n=0;n<1000U;n++){e=get(p,1,0x1000e,&v);if(e)return e;b->ht_clock=v;if((v&0xc0U)==0xc0U)break;e=delay(p,1000U);if(e)return e;}
 if(n==1000U)return -2;
 e=put(p,1,0x1000e,(uint8_t)(v|2U));if(e)return e;
 b->stage=12;e=core_write(p,p->runtime_sdio,0x48,4U<<16);if(e)return e;
 e=put(p,0,2,6);if(e)return e;
 for(n=0;n<1000U;n++){e=get(p,0,3,&v);if(e)return e;if(v==6U)break;e=delay(p,1000U);if(e)return e;}
 if(n==1000U)return -2;b->f2_ready=1;
 e=core_write(p,p->runtime_sdio,0x24,0x200000f0U);if(e)return e;
 e=put(p,1,0x10008,8);if(e)return e;
 b->stage=13;e=boot_wait_credit(p);if(e)return e;
 b->stage=14;e=boot_query(p,"ver",4,256,out,&size);if(e)return e;
 for(i=0;i<size&&out[i];i++){
  if(i>=sizeof(b->version)-1U||out[i]<9U||out[i]>126U||(out[i]>13U&&out[i]<32U))return -18;
  b->version[i]=(out[i]<32U)?' ':(char)out[i];
 }
 if(!i||i==size)return -18;b->version[i]=0;b->version_valid=1;
 b->stage=15;e=boot_query(p,"cur_etheraddr",14,32,out,&size);if(e)return e;
 /* Pinned dhd_prot_init copies ETHER_ADDR_LEN from its larger query
  * buffer. Accept a bounded response prefix, never fewer than six bytes. */
 if(size<6U)return -18;
 for(i=0;i<6;i++)b->mac[i]=out[i];
 for(i=0;i<6;i++)if(out[i]!=f->mac[i])return -20;
 b->mac_valid=1;b->stage=16;return 0;
}
static void boot_cleanup(struct probe *p,int abort_frame){
 struct leo_wifi_boot_report *b=&p->r->boot;int e;
 if(!b->attempted)return;
 /* Dedicated finite cleanup allowance, followed independently by board off.
  * No retry, interrupt registration, scan, join, regulatory or RF settings. */
 p->operation_base=p->r->runtime.operations;p->boot_active=0;p->runtime_start=p->io->now_ns(p->io->cookie);p->runtime_limit=1000000000ULL;p->runtime_active=1;
 if((b->result||abort_frame)&&b->f2_ready){
  e=put(p,0,6,2);if(e&&!b->cleanup_result)b->cleanup_result=e;
  e=put(p,1,0x1000d,p->f2_last_write?2:1);if(e&&!b->cleanup_result)b->cleanup_result=e;
 }
 e=put(p,0,2,2);if(e&&!b->cleanup_result)b->cleanup_result=e;
 e=core_write(p,p->runtime_sdio,0x24,0);if(e&&!b->cleanup_result)b->cleanup_result=e;
 e=put(p,1,0x1000e,0x21);if(e&&!b->cleanup_result)b->cleanup_result=e;
 p->runtime_active=0;
}
static void note_cleanup(struct probe *p,int r){if(r&&!p->r->cleanup_result)p->r->cleanup_result=r;}
static void cleanup(struct probe *p){
 unsigned i;int r;
 /* CMD52 is not affected by data-line width. Restore card before host;
  * do not overwrite primary download/boot failure with cleanup failure. */
 if(p->bus_saved){
  uint8_t check;
  r=put(p,0,7,p->saved_bus_if);note_cleanup(p,r);
  if(!r){r=get(p,0,7,&check);note_cleanup(p,r);if(!r&&check!=p->saved_bus_if)note_cleanup(p,-8);}
  note_cleanup(p,wr(p,4,p->host_clock));
 }
 /* Restore the conservative delay BEFORE lowering the clock, including a
  * failed restore RPC. This private timing state is not the report snapshot. */
 p->write_delay_us=50U;
 if(p->clock_changed)note_cleanup(p,rpc(p,58,66,1));
 if(p->host){static const unsigned offsets[6]={0x3c,0x40,0xc,0x2c,4,0};for(i=0;i<6;i++)note_cleanup(p,wr(p,offsets[i],0));if(!p->r->cleanup_result)p->r->cleanup_steps|=1;}
 if(p->r->power_steps&2U){
  /* Linux Leo off sequence: off mux,100ms,RFTX off,100ms,shutdown low,100ms.
   * Continue bounded cleanup after failure, preserving first cleanup error. */
  for(i=51;i<=56;i++){r=rpc(p,37,cfg(i,0,1,0,1),0);note_cleanup(p,r);}
  r=rpc(p,37,cfg(152,0,1,0,1),0);note_cleanup(p,r);note_cleanup(p,delay(p,100000));
  if(p->r->power_steps&32U){r=rpc(p,30,11,0);note_cleanup(p,r);if(!r)p->r->cleanup_steps|=2;}
  note_cleanup(p,delay(p,100000));
 }
 if(p->r->power_steps&1U){p->io->shutdown(p->io->cookie,0);p->r->cleanup_steps|=4;note_cleanup(p,delay(p,100000));}
 if(p->r->power_steps&16U){p->io->gate(p->io->cookie,p->gate!=0);p->r->cleanup_steps|=8;}
 if(p->r->power_steps&8U)note_cleanup(p,rpc(p,51,66,0));
 if(p->r->power_steps&4U)note_cleanup(p,rpc(p,51,17,0));
}
static int probe_mode(const struct leo_wifi_io *io,struct leo_wifi_report *report,int prepare,const struct leo_wifi_firmware *firmware,unsigned policy,struct probe *keep){
 struct probe p;uint64_t start;uint32_t response;uint8_t v;unsigned i,n;int r=-1;
 if(!report)return -1;for(i=0;i<sizeof(*report);i++)((uint8_t*)report)[i]=0;
 report->result=-1;report->rpc_status=UINT32_MAX;
 if(policy&&(!firmware||(policy!=LEO_WIFI_MAC_FACTORY_SOURCE&&policy!=LEO_WIFI_MAC_LOCAL_CONFIG)||
    (firmware->mac[0]&1U)||((firmware->mac[0]&2U)!=0)!=(policy==LEO_WIFI_MAC_LOCAL_CONFIG)))return -1;
 if(!io||!io->read||!io->write||!io->now_ns||!io->delay_us||!io->rpc||!io->shutdown||!io->gate||!io->irq||!io->poll_bound)return -1;
 if(!__sync_bool_compare_and_swap(&radio_lease,0U,1U)){report->result=-21;return -21;}
 p.io=io;p.r=report;p.write_delay_us=50U;p.gate=0;p.host=0;p.runtime_active=0;p.runtime_start=0;p.runtime_limit=5000000000ULL;p.boot_start=0;p.boot_active=0;p.live_active=0;p.f2_last_write=0;p.tx_blocked=0;p.tx_seq=0;p.tx_max=0;p.rx_seq=0;p.rx_seeded=0;p.rx_pending=0;p.operation_base=0;p.runtime_sdio=0;p.runtime_arm=0;p.runtime_ram=0;p.ram_limit=0;p.runtime_window=0;p.runtime_window_valid=0;p.inventory_active=0;p.inventory_start=0;p.current_base=0;p.ram_base=0;p.bridge_base=0;p.host_clock=0;p.saved_bus_if=0;p.bus_saved=0;p.clock_changed=0;p.common_funce_seen=0;start=io->now_ns(io->cookie);
 report->stage=1;r=rpc(&p,37,cfg(129,0,1,0,0),0);if(r)goto out;
 report->power_steps|=1;io->shutdown(io->cookie,0);
 report->stage=2;report->power_steps|=2; /* off table needed even after partial mux */
 for(i=51;i<=56;i++){r=rpc(&p,37,cfg(i,1,1,i==56?0:3,i>=55?3:1),0);if(r)goto out;}
 r=rpc(&p,37,cfg(152,0,0,0,1),0);if(r)goto out;if((r=delay(&p,50000)))goto out;
 report->stage=3;report->power_steps|=32;r=rpc(&p,30,11,1);if(r)goto out;if((r=delay(&p,100000)))goto out;
 io->shutdown(io->cookie,1);if((r=delay(&p,100000)))goto out;
 report->stage=4;r=rpc(&p,50,17,0);if(r)goto out;report->power_steps|=4;
 r=rpc(&p,58,66,1);if(r)goto out;r=rpc(&p,50,66,0);if(r)goto out;report->power_steps|=8;
 p.gate=io->gate(io->cookie,1);report->power_steps|=16;p.host=1;
 if((r=wr(&p,0x3c,0)))goto out;if((r=wr(&p,0x40,0)))goto out;if((r=wr(&p,0xc,0)))goto out;if((r=wr(&p,0x2c,0)))goto out;
 if((r=wr(&p,0x38,0x07c007ff)))goto out;if((r=wr(&p,4,B(8)|B(12)|B(15))))goto out;if((r=wr(&p,0,2)))goto out;if((r=delay(&p,1000)))goto out;
 if((r=wr(&p,0,3)))goto out;if((r=delay(&p,1000)))goto out;
 report->stage=5;r=cmd(&p,0,0,0,0);if(r)goto out;r=cmd(&p,5,0,3,&response);if(r)goto out;
 if(((response>>28)&7U)<2||!(response&0x10000U)){r=-8;goto out;}
 report->stage=6;
 for(n=0;n<100;n++){r=cmd(&p,5,0x10000,3,&response);if(r)goto out;report->ocr=response;if(((response>>28)&7U)<2||!(response&0x10000U)){r=-8;goto out;}if(response&B(31))break;if((r=delay(&p,10000)))goto out;}
 if(n==100){r=-2;goto out;}
 report->stage=7;r=cmd(&p,3,0,1,&response);if(r)goto out;
 if(!(response&0xffff0000U)||(response&0xe000U)){r=-8;goto out;}report->rca=response&0xffff0000U;
 r=cmd(&p,7,report->rca,2,&response);if(r)goto out;
 if(response&0xfdffe008U){r=-8;goto out;}
 report->stage=8;r=get(&p,0,0,&v);if(r)goto out;report->cccr=v;
 r=get(&p,0,8,&v);if(r)goto out;report->caps=v;
 r=pointer(&p,9,&report->cis);if(r)goto out;r=pointer(&p,0x109,&report->f1cis);if(r)goto out;
 r=cis(&p,report->cis,0);if(r)goto out;r=cis(&p,report->f1cis,1);if(r)goto out;if(report->vendor!=0x2d0U||report->device!=0x4329U){r=-8;goto out;}
 report->stage=9;r=put(&p,0,4,0);if(r)goto out;r=put(&p,0,2,2);if(r)goto out;
 for(n=0;n<100;n++){r=get(&p,0,3,&v);if(r)goto out;if(v&2)break;if((r=delay(&p,10000)))goto out;}
 if(n==100){r=-2;goto out;}report->stage=10;r=chip(&p);if(r)goto out;
 report->stage=11;report->irq_level=io->irq(io->cookie);
 {uint32_t saved_command=report->command,saved_status=report->status;
  p.inventory_start=io->now_ns(io->cookie);p.inventory_active=1;report->inventory_result=inventory(&p);p.inventory_active=0;
  report->inventory_command=report->command;report->inventory_status=report->status;
  report->command=saved_command;report->status=saved_status;}
 if(prepare&&!report->inventory_result){
  uint32_t saved_command=report->command,saved_status=report->status;
  p.runtime_start=io->now_ns(io->cookie);p.runtime_active=1;
  if(firmware){report->runtime.attempted=1;report->runtime.result=runtime_bus_profile(&p);}
  if(!report->runtime.result)report->runtime.result=runtime_prepare(&p);
  if(!report->runtime.result&&firmware){p.runtime_limit=120000000000ULL;report->runtime.result=runtime_download(&p,firmware);}
  if(policy&&!report->runtime.result){
   uint32_t download_command=report->command,download_status=report->status,download_address=report->runtime.address;
   p.runtime_limit=150000000000ULL;p.boot_start=io->now_ns(io->cookie);p.boot_active=1;report->boot.result=runtime_boot(&p,firmware,policy);
   report->boot.command=report->command;report->boot.status=report->status;report->boot.address=report->runtime.address;
   if(!keep||report->boot.result)boot_cleanup(&p,0);report->command=download_command;report->status=download_status;report->runtime.address=download_address;
  }
  p.runtime_active=0;report->runtime.command=report->command;report->runtime.status=report->status;
  report->command=saved_command;report->status=saved_status;
 }
out:
 if(keep&&!r&&!report->inventory_result&&!report->runtime.result&&report->runtime.token_verified&&report->boot.attempted&&!report->boot.result){
  p.runtime_active=0;p.boot_active=0;p.live_active=1;report->result=0;report->elapsed_ns=io->now_ns(io->cookie)-start;*keep=p;return 0;
 }
 report->result=r;note_cleanup(&p,report->runtime.cleanup_result);note_cleanup(&p,report->boot.cleanup_result);{uint32_t saved=report->rpc_status;cleanup(&p);report->cleanup_rpc_status=report->rpc_status;report->rpc_status=saved;}report->elapsed_ns=io->now_ns(io->cookie)-start;__sync_lock_release(&radio_lease);return r;
}

int leo_wifi_probe(const struct leo_wifi_io *io,struct leo_wifi_report *r){return probe_mode(io,r,0,0,0,0);}
int leo_wifi_prepare_probe(const struct leo_wifi_io *io,struct leo_wifi_report *r){return probe_mode(io,r,1,0,0,0);}

int leo_wifi_download_probe(const struct leo_wifi_io *io,const struct leo_wifi_firmware *f,struct leo_wifi_report *r){if(!f)return -1;return probe_mode(io,r,1,f,0,0);}

int leo_wifi_boot_probe(const struct leo_wifi_io *io,const struct leo_wifi_firmware *f,unsigned policy,struct leo_wifi_report *r){return probe_mode(io,r,1,f,policy?policy:UINT32_MAX,0);}


#define SESSION_MAGIC 0x57465331U
struct ethernet_slot {uint32_t length;uint8_t bytes[LEO_WIFI_ETHERNET_MAX];};
struct leo_wifi_session {
 uint32_t magic;struct leo_wifi_io io;struct leo_wifi_report report,wire;struct probe p;uint64_t live_start;
 struct leo_wifi_session_stats stats;uint32_t tx_head,rx_head;uint16_t request;
 uint64_t association_start,scan_start;uint32_t ssid_size,ssid_ok,keyed,eventmask_ready,supplicant_enabled;
 uint32_t join_request_sent,qualification_phase,association_epoch,qualification_epoch,qualification_attempt;
 uint8_t ssid[32],bssid[6],link_bssid[6],key_bssid[6];
 struct ethernet_slot tx[LEO_WIFI_SESSION_QUEUE],rx[LEO_WIFI_SESSION_QUEUE];
};
static int session_valid(struct leo_wifi_session *s){return s&&s->magic==SESSION_MAGIC;}
static int session_active(struct leo_wifi_session *s){return session_valid(s)&&s->stats.active&&!s->stats.fault;}
static int session_result(struct leo_wifi_session *s,int e){
 s->p.runtime_active=0;s->stats.last_result=e;s->stats.command=s->wire.command;s->stats.status=s->wire.status;s->stats.address=s->wire.runtime.address;
 if(e<0&&e!=-19){s->stats.fault=e;s->stats.association=0;s->stats.scan_pending=0;s->stats.raw_link=0;if(s->stats.link_up){s->stats.link_up=0;++s->stats.link_generation;}}
 return e;
}
static void session_begin(struct leo_wifi_session *s,uint32_t us){
 s->p.operation_base=s->wire.runtime.operations;s->p.runtime_start=s->io.now_ns(s->io.cookie);s->p.runtime_limit=(uint64_t)us*1000U;s->p.runtime_active=1;s->p.boot_active=0;
}
uint32_t leo_wifi_session_size(void){return (uint32_t)sizeof(struct leo_wifi_session);}
int leo_wifi_session_open(void *mem,uint32_t bytes,const struct leo_wifi_io *io,const struct leo_wifi_firmware *f,unsigned policy,struct leo_wifi_session **out,struct leo_wifi_report *report){
 struct leo_wifi_session *s=(struct leo_wifi_session *)mem;uint32_t i;int e;
 if(out)*out=0;
 if(!mem||((uintptr_t)mem&7U)||bytes<sizeof(*s)||!io||!out)return -1;
 if(s->magic==SESSION_MAGIC&&s->stats.active)return -21;
 for(i=0;i<sizeof(*s);i++)((uint8_t*)s)[i]=0;s->magic=SESSION_MAGIC;s->io=*io;
 e=probe_mode(&s->io,&s->report,1,f,policy?policy:UINT32_MAX,&s->p);
 if(!e&&s->report.boot.attempted&&!s->report.boot.result&&s->p.live_active){
  s->wire=s->report;s->p.r=&s->wire;s->live_start=s->io.now_ns(s->io.cookie);
  s->stats.active=1;s->request=(uint16_t)s->report.boot.cdc_request;*out=s;
 }else {
  if(!e)e=s->report.inventory_result?s->report.inventory_result:(s->report.runtime.result?s->report.runtime.result:(s->report.boot.result?s->report.boot.result:-1));
  s->stats.last_result=e;
 }
 if(report)*report=s->report;return e;
}
int leo_wifi_session_ready(struct leo_wifi_session *s,uint8_t mac[6]){
 unsigned i;if(!session_active(s)||!mac)return 0;for(i=0;i<6;i++)mac[i]=s->report.boot.mac[i];return 1;
}
int leo_wifi_session_enable(struct leo_wifi_session *s,int on){
 if(!session_valid(s)||!s->stats.active||(on!=0&&on!=1)||(on&&s->stats.fault))return -1;
 s->stats.enabled=(uint32_t)on;
 if(!on){s->stats.dropped+=s->stats.tx_queued+s->stats.rx_queued;s->stats.tx_queued=0;s->stats.rx_queued=0;s->tx_head=s->rx_head=0;}
 return 0;
}
int leo_wifi_session_enqueue(struct leo_wifi_session *s,const uint8_t *bytes,uint32_t size){
 uint32_t slot,i;if(!session_active(s)||!s->stats.enabled||!bytes||size<14U||size>LEO_WIFI_ETHERNET_MAX)return -1;
 if(s->stats.tx_queued==LEO_WIFI_SESSION_QUEUE)return 1;
 slot=(s->tx_head+s->stats.tx_queued)%LEO_WIFI_SESSION_QUEUE;s->tx[slot].length=size;
 for(i=0;i<size;i++)s->tx[slot].bytes[i]=bytes[i];++s->stats.tx_queued;++s->stats.tx_accepted;return 0;
}
int leo_wifi_session_receive(struct leo_wifi_session *s,uint8_t *bytes,uint32_t capacity,uint32_t *size){
 struct ethernet_slot *slot;uint32_t i;if(size)*size=0;
 if(!session_valid(s)||!bytes||!size)return -1;if(!session_active(s)||!s->stats.enabled||!s->stats.rx_queued)return 0;
 slot=&s->rx[s->rx_head];*size=slot->length;if(capacity<slot->length)return -1;
 for(i=0;i<slot->length;i++)bytes[i]=slot->bytes[i];s->rx_head=(s->rx_head+1U)%LEO_WIFI_SESSION_QUEUE;--s->stats.rx_queued;return 1;
}
static uint32_t net16(const uint8_t *b){return ((uint32_t)b[0]<<8)|b[1];}
static uint32_t net32(const uint8_t *b){return ((uint32_t)b[0]<<24)|((uint32_t)b[1]<<16)|((uint32_t)b[2]<<8)|b[3];}
static int same_mac(const uint8_t *a,const uint8_t *b){unsigned i;for(i=0;i<6;i++)if(a[i]!=b[i])return 0;return 1;}
static void session_link(struct leo_wifi_session *s,uint32_t up){if(s->stats.link_up!=up){s->stats.link_up=up;++s->stats.link_generation;}}
static void association_clear(struct leo_wifi_session *s){unsigned i;++s->association_epoch;s->join_request_sent=0;s->qualification_phase=0;s->stats.association=0;s->stats.raw_link=0;s->ssid_ok=s->keyed=0;for(i=0;i<6;i++)s->bssid[i]=s->link_bssid[i]=s->key_bssid[i]=0;session_link(s,0);}
static void session_payload(struct leo_wifi_session *s,unsigned channel,const uint8_t *bytes,uint32_t size){
 uint32_t slot,i;
 if(channel==0U)return;
 /* Pinned BDC v1 is exactly four bytes; this session owns STA interface0. */
 if(size<4U||(bytes[0]>>4)!=1U||(bytes[2]&15U)){++s->stats.dropped;return;}
 bytes+=4U;size-=4U;
 if(channel==1U){
  /* Packed bcm_event_t: Ethernet14, BCM vendor10, wl_event_msg46. Fields
   * are network byte order. Only an authentic LINK event changes link state. */
  if(size<70U||net16(bytes+12)!=0x886cU||net16(bytes+14)!=0x8001U||bytes[18]!=0||
     bytes[19]!=0||bytes[20]!=0x10U||bytes[21]!=0x18U||net16(bytes+22)!=1U||net16(bytes+24)!=1U||
     net32(bytes+44)>size-70U){++s->stats.dropped;return;}
  {uint32_t type=net32(bytes+28),status=net32(bytes+32),reason=net32(bytes+36);const uint8_t *mac=bytes+48;
   /* Linux htcleo wl_iw_event handles LINK16 and NDIS_LINK18 identically.
    * Canonicalize before every identity, epoch and disconnect decision. */
   if(type==18U)type=16U;
   if(type==26U&&s->stats.scan_pending){s->stats.scan_pending=0;s->stats.scan_status=status;++s->stats.scan_generation;}
   if(!s->stats.association||!s->join_request_sent){if(type==16U)s->stats.raw_link=(net16(bytes+26)&1U)&&status==0U;return;}
   /* Only LINK/SETSSID identify a peer. Stock 4.218.93.0 passes a NULL
    * address when constructing PSK_SUP; its serialized address is not a
    * replacement AP identity. Verify current WPA state via the firmware. */
   {int identity=(type==0U&&status==0U)||(type==16U&&status==0U&&(net16(bytes+26)&1U));
    int valid_mac=!(mac[0]&1U)&&(mac[0]|mac[1]|mac[2]|mac[3]|mac[4]|mac[5]);
    if(identity&&!valid_mac)return;
    if(identity&&((s->ssid_ok&&!same_mac(mac,s->bssid))||(s->stats.raw_link&&!same_mac(mac,s->link_bssid)))){
     if(!s->keyed||!same_mac(mac,s->key_bssid))s->keyed=0;
     s->ssid_ok=0;s->stats.raw_link=0;session_link(s,0);
    }
   }
   if(type==0U||type==16U||type==46U){++s->association_epoch;s->qualification_phase=0;}
   if(type==0U){s->stats.association_status=status;s->stats.association_reason=reason;
    if(status){s->stats.association_result=-22;association_clear(s);return;}
    if((mac[0]&1U)||!(mac[0]|mac[1]|mac[2]|mac[3]|mac[4]|mac[5]))return;
    for(i=0;i<6;i++)s->bssid[i]=mac[i];s->ssid_ok=1;
   }else if(type==16U){s->stats.raw_link=(net16(bytes+26)&1U)&&status==0U;
    if(!s->stats.raw_link){association_clear(s);return;}for(i=0;i<6;i++)s->link_bssid[i]=mac[i];
   }else if(type==46U&&s->stats.security==LEO_WIFI_SECURITY_WPA2_PSK){s->stats.supplicant_status=status;
    if(status!=6U){s->stats.association_status=status;s->stats.association_reason=reason;s->stats.association_result=-22;association_clear(s);return;}
    for(i=0;i<6;i++)s->key_bssid[i]=mac[i];s->keyed=1;
   }else if(type==5U||type==6U||type==11U||type==12U){
    /* Once BSSID is known, unrelated peer indications cannot drop this link. */
    if(!s->ssid_ok||same_mac(mac,s->bssid)){s->stats.association_status=status;s->stats.association_reason=reason;association_clear(s);}
   }
  }
  return;
 }
 if(size<14U||size>LEO_WIFI_ETHERNET_MAX||!s->stats.enabled||s->stats.rx_queued==LEO_WIFI_SESSION_QUEUE){++s->stats.dropped;return;}
 slot=(s->rx_head+s->stats.rx_queued)%LEO_WIFI_SESSION_QUEUE;s->rx[slot].length=size;
 for(i=0;i<size;i++)s->rx[slot].bytes[i]=bytes[i];++s->stats.rx_queued;++s->stats.rx_received;
}
static int session_frame(struct leo_wifi_session *s,uint8_t bytes[2048],uint32_t *len,uint32_t *off,unsigned *channel){
 int e=boot_frame(&s->p,bytes,len,off,channel);if(e>0&&*channel)session_payload(s,*channel,bytes+*off,*len-*off);return e;
}
static int session_tx(struct leo_wifi_session *s){
 uint8_t bytes[1536];struct ethernet_slot *slot=&s->tx[s->tx_head];uint32_t n=16U+slot->length,padded=(n+63U)&~63U,i;int e;
 for(i=0;i<padded;i++)bytes[i]=0;
 bytes[0]=(uint8_t)n;bytes[1]=(uint8_t)(n>>8);bytes[2]=(uint8_t)~n;bytes[3]=(uint8_t)(~n>>8);
 bytes[4]=s->p.tx_seq;bytes[5]=2;bytes[7]=12;bytes[12]=0x10;
 for(i=0;i<slot->length;i++)bytes[16U+i]=slot->bytes[i];
 e=fifo_bytes(&s->p,bytes,padded,1);if(e)return e;
 s->p.tx_seq=(uint8_t)(s->p.tx_seq+1U);s->tx_head=(s->tx_head+1U)%LEO_WIFI_SESSION_QUEUE;--s->stats.tx_queued;++s->stats.tx_completed;return 0;
}
static int session_credit(struct leo_wifi_session *s){uint8_t d=(uint8_t)(s->p.tx_max-s->p.tx_seq);return !s->p.tx_blocked&&d&&d<=64U;}

int leo_wifi_session_poll(struct leo_wifi_session *s,uint32_t maximum,uint32_t us){
 uint8_t bytes[2048];uint32_t work=0,len,off;unsigned channel;int e;uint64_t start;
 if(!session_active(s)||!maximum||maximum>8U||!us||us>1000000U)return -1;
 start=s->io.now_ns(s->io.cookie);
 if(s->stats.association&&!s->stats.link_up&&start-s->association_start>=30000000000ULL){s->stats.association_status=2;s->stats.association_result=-2;association_clear(s);}
 if(s->stats.scan_pending&&start-s->scan_start>=30000000000ULL){s->stats.scan_pending=0;s->stats.scan_status=2;++s->stats.scan_generation;}
 session_begin(s,us);
 while(work<maximum){
  e=session_frame(s,bytes,&len,&off,&channel);if(e<0)return session_result(s,e);if(e)++work;
  if(work<maximum&&s->stats.enabled&&s->stats.tx_queued&&session_credit(s)){
   e=session_tx(s);if(e)return session_result(s,e);++work;
  }else if(!e)break;
  if(budget(&s->p))break;
 }
 session_result(s,0);return (int)work;
}
static void wipe_bytes(uint8_t *b,uint32_t size){volatile uint8_t *v=b;while(size--)*v++=0;}
int leo_wifi_session_ioctl(struct leo_wifi_session *s,uint32_t command,int set,uint8_t *buffer,uint32_t capacity,uint32_t *actual,uint32_t us){
 uint8_t tx[1536],rx[2048];uint32_t logical=28U+capacity,padded=(logical+63U)&~63U,i,n,len,off,flags,size,id;unsigned channel;int e;
 if(actual)*actual=0;
 if(!session_active(s)||!actual||(set!=0&&set!=1)||capacity>1500U||(!buffer&&capacity)||!us||us>2000000U)return -1;
 session_begin(s,us);
 for(n=0;n<2000U;n++){
  e=session_frame(s,rx,&len,&off,&channel);if(e<0)return session_result(s,e);if(session_credit(s))break;
  e=delay(&s->p,1000U);if(e)return session_result(s,e);
 }
 if(n==2000U)return session_result(s,-2);
 for(i=0;i<padded;i++)tx[i]=0;
 tx[0]=(uint8_t)logical;tx[1]=(uint8_t)(logical>>8);tx[2]=(uint8_t)~logical;tx[3]=(uint8_t)(~logical>>8);tx[4]=s->p.tx_seq;tx[7]=12;
 s->stats.last_cdc_command=command;
 id=++s->request;s->stats.cdc_request=id;save_le32(tx+12,command);save_le32(tx+16,capacity);save_le32(tx+20,(id<<16)|(set?2U:0U));
 for(i=0;i<capacity;i++)tx[28U+i]=buffer[i];
 e=fifo_bytes(&s->p,tx,padded,1);wipe_bytes(tx,padded);if(e)return session_result(s,e);s->p.tx_seq=(uint8_t)(s->p.tx_seq+1U);
 /* Candidate events cannot be admitted while waiting to send SET_SSID. */
 if(command==26U&&set&&s->stats.association)s->join_request_sent=1;
 for(n=0;n<2000U;n++){
  e=session_frame(s,rx,&len,&off,&channel);if(e<0)return session_result(s,e);
  if(e&&channel==0U){
   if(len-off<16U)return session_result(s,-18);flags=load_le32(rx+off+8U);if((flags>>16)!=id)continue;
   if(load_le32(rx+off)!=command||(flags&0xfffcU)||(!set&&(flags&2U)))return session_result(s,-18);
   s->stats.cdc_status=load_le32(rx+off+12U);if((flags&1U)||s->stats.cdc_status)return session_result(s,-19);
   /* Pinned set_ioctl consumes status, not an echoed input length/payload. */
   if(set)return session_result(s,0);
   size=load_le32(rx+off+4U);if(size>capacity||size>len-off-16U)return session_result(s,-18);
   for(i=0;i<size;i++)buffer[i]=rx[off+16U+i];*actual=size;return session_result(s,0);
  }
  e=delay(&s->p,1000U);if(e)return session_result(s,e);
 }
 return session_result(s,-2);
}
/* Numeric ioctls and wire layouts are from pinned wlioctl.h/wl_iw.c.
 * No channel, power, country or board-calibration override is issued here. */
static int session_command(struct leo_wifi_session *s,uint32_t command,int set,uint8_t *buffer,uint32_t size){uint32_t actual;return leo_wifi_session_ioctl(s,command,set,buffer,size,&actual,2000000U);}
static int session_integer(struct leo_wifi_session *s,uint32_t command,uint32_t value){uint8_t b[4];save_le32(b,value);return session_command(s,command,1,b,4);}
static int session_events(struct leo_wifi_session *s){
 uint8_t b[28],mask[16];uint32_t n,i;int e;static const uint8_t events[]={0,5,6,11,12,16,18,26,46};
 if(s->eventmask_ready)return 0;for(i=0;i<sizeof(b);i++)b[i]=0;
 /* GET returns its data at byte0, replacing the iovar input. Preserve all
  * existing bits, including firmware/client events this port does not own. */
 for(i=0;i<11;i++)b[i]=((const uint8_t*)"event_msgs")[i];
 e=leo_wifi_session_ioctl(s,262,0,b,sizeof(b),&n,2000000U);if(e)return e;if(n<16U)return session_result(s,-18);
 for(i=0;i<16;i++)mask[i]=b[i];for(i=0;i<sizeof(events);i++)mask[events[i]/8U]|=(uint8_t)(1U<<(events[i]%8U));
 for(i=0;i<11;i++)b[i]=((const uint8_t*)"event_msgs")[i];for(i=0;i<16;i++)b[11+i]=mask[i];
 e=session_command(s,263,1,b,27);if(!e)s->eventmask_ready=1;return e;
}
int leo_wifi_session_disconnect(struct leo_wifi_session *s){
 int e;if(!session_active(s))return -1;association_clear(s);s->stats.scan_pending=0;
 s->stats.dropped+=s->stats.tx_queued+s->stats.rx_queued;s->stats.tx_queued=s->stats.rx_queued=0;s->tx_head=s->rx_head=0;
 e=session_integer(s,3,0);return e;
}
int leo_wifi_session_power_save(struct leo_wifi_session *s,int on,uint32_t *saved){
 uint8_t b[4]={0,0,0,0};uint32_t n=0;int e;
 if(!session_active(s)||!saved)return -1;
 if(!on)return session_integer(s,86,*saved);           /* WLC_SET_PM */
 e=leo_wifi_session_ioctl(s,85,0,b,4,&n,2000000U);if(e)return e; /* WLC_GET_PM */
 if(n<4U||load_le32(b)>2U)return -19;
 *saved=load_le32(b);return session_integer(s,86,2);
}
/* Drain the already queued event backlog while candidacy is disabled. One
 * credit-bearing frame is not a quiet boundary: more old events may follow.
 * No wire epoch exists; current identity queries remain mandatory as well. */
static int session_drain_before_join(struct leo_wifi_session *s)
{
 uint8_t bytes[2048];uint32_t n,len,off;unsigned channel;int e;
 session_begin(s,2000000U);
 for(n=0;n<64U;n++){
  e=session_frame(s,bytes,&len,&off,&channel);
  if(e<0)return session_result(s,e);
  if(!e)return session_result(s,0);
 }
 return session_result(s,-18); /* No bounded quiet boundary: do not arm. */
}
static int session_association_expired(struct leo_wifi_session *s)
{
 uint64_t now=s->io.now_ns(s->io.cookie);
 if(s->stats.association&&!s->stats.link_up&&
    (now<s->association_start||now-s->association_start>=30000000000ULL)){
  s->stats.association_status=2;s->stats.association_result=-2;association_clear(s);return 1;
 }
 return 0;
}
int leo_wifi_session_join(struct leo_wifi_session *s,const uint8_t *ssid,uint32_t n,unsigned security,const uint8_t *pmk){
 uint8_t b[68];uint32_t i;int e;
 if(!session_active(s)||!ssid||!n||n>32U||(security!=1U&&security!=2U)||(security==2U&&!pmk)||(security==1U&&pmk))return -1;
 ++s->stats.association_attempt;s->stats.association_result=0;s->stats.association_cdc_status=0;
 e=leo_wifi_session_disconnect(s);if(e)goto fail;
 s->stats.security=security;s->stats.association_status=0;s->stats.association_reason=0;s->stats.supplicant_status=0;s->ssid_size=n;
 for(i=0;i<n;i++)s->ssid[i]=ssid[i];
 e=session_events(s);if(e)goto fail;
 e=session_integer(s,118,0);if(e)goto fail;e=session_integer(s,20,1);if(e)goto fail;
 e=session_integer(s,22,0);if(e)goto fail;e=session_integer(s,165,security==2U?128U:0U);if(e)goto fail;
 e=session_integer(s,134,security==2U?4U:0U);if(e)goto fail;
 if(security==2U||s->supplicant_enabled){
  for(i=0;i<12;i++)b[i]=0;for(i=0;i<8;i++)b[i]=((const uint8_t*)"sup_wpa")[i];save_le32(b+8,security==2U?1U:0U);
  e=session_command(s,263,1,b,12);if(e)goto fail;s->supplicant_enabled=security==2U;
 }
 e=session_integer(s,2,0);if(e)goto fail;
 if(security==2U){
  /* Pinned wl_iw.c accepts64 hex PMK characters with PASSPHRASE flag1.
   * Convert caller's32 binary bytes; never retain/log plaintext credentials. */
  const uint8_t *hex=(const uint8_t*)"0123456789abcdef";
  for(i=0;i<68;i++)b[i]=0;b[0]=64;b[2]=1;for(i=0;i<32;i++){b[4+2*i]=hex[pmk[i]>>4];b[5+2*i]=hex[pmk[i]&15U];}
  e=session_command(s,268,1,b,68);wipe_bytes(b,68);if(e)goto fail;
 }
 for(i=0;i<36;i++)b[i]=0;save_le32(b,n);for(i=0;i<n;i++)b[4+i]=ssid[i];
 e=session_drain_before_join(s);if(e)goto fail;
 /* Ignore/drain preceding event state; fresh query verification also checks
  * configured SSID and current firmware BSSID before publishing any link. */
 association_clear(s);s->stats.association=1;s->association_start=s->io.now_ns(s->io.cookie);
 e=session_command(s,26,1,b,36);if(!e)return 0;
 fail:
 association_clear(s);s->stats.association_status=0xffffffffU;s->stats.association_result=e;s->stats.association_cdc_status=s->stats.cdc_status;
 if(session_active(s)){int stop=session_integer(s,3,0);if(stop&&e==-19)return stop;}
 return e;
}
static int zero_mac(const uint8_t *m){return !(m[0]|m[1]|m[2]|m[3]|m[4]|m[5]);}
static int session_link_candidate(struct leo_wifi_session *s)
{
 return s->stats.association&&s->join_request_sent&&s->ssid_ok&&s->stats.raw_link&&same_mac(s->bssid,s->link_bssid)&&
  (s->stats.security==1U||s->keyed);
}
/* Worker-only control work, separate from the short data/event polling slice.
 * One real CDC query per call, never two partial deadlines in one poll budget.
 * A fresh PSK_SUP KEYED is only a hint: its address is not a BSSID contract.
 * Matching LINK/SET_SSID, current firmware SSID/BSSID and sup_auth_status=6
 * bind WPA authentication to this attempt before any link is published.
 * OPEN networks retain identity-only verification and never query WPA state. */
int leo_wifi_session_qualify(struct leo_wifi_session *s,uint32_t us)
{
 uint8_t b[36];uint32_t n,i,epoch,attempt;int e;
 if(!session_active(s)||!us||us>2000000U)return -1;
 if(session_association_expired(s))return 0;
 if(s->stats.link_up||!session_link_candidate(s)){s->qualification_phase=0;return 0;}
 epoch=s->association_epoch;attempt=s->stats.association_attempt;
 if(s->qualification_phase&&(s->qualification_epoch!=epoch||s->qualification_attempt!=attempt))s->qualification_phase=0;
 for(i=0;i<sizeof(b);i++)b[i]=0;
 if(!s->qualification_phase){
  e=leo_wifi_session_ioctl(s,25,0,b,36,&n,us);if(e)return e;
  if(session_association_expired(s))return 0;
  if(!session_link_candidate(s)||s->association_epoch!=epoch||s->stats.association_attempt!=attempt)return 0;
  if(n!=36U||load_le32(b)!=s->ssid_size)return 0;
  for(i=0;i<s->ssid_size;i++)if(b[4+i]!=s->ssid[i])return 0;
  s->qualification_phase=1;s->qualification_epoch=epoch;s->qualification_attempt=attempt;return 0;
 }
 if(s->qualification_phase==1U){
  s->qualification_phase=0;
  e=leo_wifi_session_ioctl(s,23,0,b,6,&n,us);if(e)return e;
  if(session_association_expired(s))return 0;
  if(n!=6U||!session_link_candidate(s)||s->association_epoch!=epoch||s->stats.association_attempt!=attempt||
     !same_mac(b,s->bssid)||!same_mac(b,s->link_bssid))return 0;
  if(s->stats.security==1U){session_link(s,1);return 0;}
  s->qualification_phase=2;return 0;
 }
 s->qualification_phase=0;
 /* Exact stock firmware table: sup_auth_status, id7, uint32. GET id14
  * reads the current supplicant state (not the optional event address).
  * Unsupported/malformed replies never qualify a WPA connection. */
 for(i=0;i<16U;i++)b[i]=((const uint8_t*)"sup_auth_status")[i];
 e=leo_wifi_session_ioctl(s,262,0,b,16,&n,us);if(e)return e;
 if(session_association_expired(s))return 0;
 if(n>=4U&&load_le32(b)==6U&&session_link_candidate(s)&&
    s->association_epoch==epoch&&s->stats.association_attempt==attempt)session_link(s,1);
 return 0;
}
int leo_wifi_session_scan(struct leo_wifi_session *s){
 uint8_t b[64];uint32_t i;int e;
 if(!session_active(s)||s->stats.association||s->stats.scan_pending)return -1;
 e=leo_wifi_session_disconnect(s);if(e)return e;e=session_events(s);if(e)return e;e=session_integer(s,118,0);if(e)return e;e=session_integer(s,20,1);if(e)return e;e=session_integer(s,2,0);if(e)return e;
 for(i=0;i<64;i++)b[i]=0;for(i=36;i<42;i++)b[i]=255;b[42]=2;for(i=44;i<60;i++)b[i]=255;
 s->stats.scan_pending=1;s->scan_start=s->io.now_ns(s->io.cookie);e=session_command(s,50,1,b,64);if(e)s->stats.scan_pending=0;return e;
}
/* v is one validated wl_bss_info108 record: its IE range lies inside the
 * record. Walks only complete IEs. RSN defaults (absent optional fields) are
 * CCMP pairwise and 802.1X AKM per 802.11i. WPA2_PSK is reported only for what
 * leo_wifi_session_join configures: RSN, AKM 00-0F-AC:2, pairwise CCMP. */
static unsigned scan_security(const uint8_t *v){
 uint32_t at=v[116]|((uint32_t)v[117]<<8),left=load_le32(v+120),len,p,c,k;const uint8_t *d;
 unsigned privacy=(v[16]&0x10U)!=0,rsn=0,psk=0,ccmp=0,wpa=0;
 while(left>=2U){
  len=v[at+1];if(len>left-2U)break;d=v+at+2U;
  if(v[at]==48U&&len>=2U&&!rsn){
   rsn=1;p=2U;
   if(len-p<4U){ccmp=1;}else{
    p+=4U;
    if(len-p<2U){ccmp=1;}else{
     c=d[p]|((uint32_t)d[p+1]<<8);p+=2U;
     if(c>(len-p)/4U)return LEO_WIFI_SECURITY_OTHER;
     for(k=0;k<c;k++)if(d[p+4U*k]==0&&d[p+4U*k+1]==0x0fU&&d[p+4U*k+2]==0xacU&&d[p+4U*k+3]==4U)ccmp=1;
     p+=4U*c;
     if(len-p>=2U){
      c=d[p]|((uint32_t)d[p+1]<<8);p+=2U;
      if(c>(len-p)/4U)return LEO_WIFI_SECURITY_OTHER;
      for(k=0;k<c;k++)if(d[p+4U*k]==0&&d[p+4U*k+1]==0x0fU&&d[p+4U*k+2]==0xacU&&d[p+4U*k+3]==2U)psk=1;
     }
    }
   }
  }else if(v[at]==221U&&len>=4U&&d[0]==0&&d[1]==0x50U&&d[2]==0xf2U&&d[3]==1U)wpa=1;
  at+=2U+len;left-=2U+len;
 }
 if(rsn)return psk&&ccmp?LEO_WIFI_SECURITY_WPA2_PSK:LEO_WIFI_SECURITY_OTHER;
 return wpa||privacy?LEO_WIFI_SECURITY_OTHER:LEO_WIFI_SECURITY_OPEN;
}
/* b is a wl_scan_results_t (buflen,version,count,records) of total trusted
 * bytes. Validate the entire reply first: never return a partially trusted
 * list. Shared by WLC_SCAN_RESULTS and "iscanresults". */
static int scan_list(const uint8_t *b,uint32_t total,uint32_t entries,struct leo_wifi_scan_entry *out,uint32_t cap,uint32_t *count){
 uint32_t i,offset=12U,size,ssize,ie,ielen;
 if(total<12U||entries>(total-12U)/124U)return -18;
 for(i=0;i<entries;i++){
  if(offset>total||total-offset<124U||load_le32(b+offset)!=108U)return -18;size=load_le32(b+offset+4);ssize=b[offset+18];
  if(size<124U||size>total-offset||ssize>32U)return -18;ie=b[offset+116]|((uint32_t)b[offset+117]<<8);ielen=load_le32(b+offset+120);
  if(ielen&&(ie<124U||ie>size||ielen>size-ie))return -18;offset+=size;
 }
 offset=12U;
 for(i=0;i<entries;i++){
  if(i<cap){uint32_t j;struct leo_wifi_scan_entry *v=&out[i];for(j=0;j<6;j++)v->bssid[j]=b[offset+8+j];v->ssid_size=b[offset+18];for(j=0;j<32;j++)v->ssid[j]=j<v->ssid_size?b[offset+19+j]:0;
   v->rssi=(int16_t)(b[offset+78]|((uint16_t)b[offset+79]<<8));v->chanspec=(uint16_t)(b[offset+72]|((uint16_t)b[offset+73]<<8));v->capability=(uint16_t)(b[offset+16]|((uint16_t)b[offset+17]<<8));
   v->security=(uint8_t)scan_security(b+offset);v->channel=(b[offset+81]&&b[offset+88])?b[offset+88]:b[offset+72];}
  offset+=load_le32(b+offset+4);
 }
 *count=entries<cap?entries:cap;return entries>cap?1:0;
}
int leo_wifi_session_scan_results(struct leo_wifi_session *s,struct leo_wifi_scan_entry *out,uint32_t cap,uint32_t *count){
 uint8_t b[1500];uint32_t i,n,total,entries;int e;
 if(count)*count=0;if(!session_active(s)||!count||(!out&&cap)||cap>64U||s->stats.scan_pending)return -1;
 for(i=0;i<sizeof(b);i++)b[i]=0;save_le32(b,sizeof(b));e=leo_wifi_session_ioctl(s,51,0,b,sizeof(b),&n,2000000U);if(e)return e;
 if(n<12U||load_le32(b+4)!=108U)return -18;total=load_le32(b);entries=load_le32(b+8);
 if(total<12U||total>n)return -18;
 return scan_list(b,total,entries,out,cap,count);
}
int leo_wifi_session_scan_request(struct leo_wifi_session *s,unsigned mode){
 uint8_t b[80];uint32_t i;int e;
 if(!session_active(s)||mode>2U)return -1;
 if(mode!=1U){
  /* A joining/associated interface is already up and must not be taken down
   * for a scan. Otherwise prepare exactly as leo_wifi_session_scan does. */
  if(!s->stats.association){e=leo_wifi_session_disconnect(s);if(e)return e;}
  e=session_events(s);if(e)return e;
  if(!s->stats.association){e=session_integer(s,118,0);if(e)return e;e=session_integer(s,20,1);if(e)return e;e=session_integer(s,2,0);if(e)return e;}
 }
 for(i=0;i<sizeof(b);i++)b[i]=0;
 s->stats.scan_pending=1;s->scan_start=s->io.now_ns(s->io.cookie);
 if(mode==2U){
  /* wl_scan_params: broadcast BSSID, any BSS type, active, firmware defaults. */
  for(i=36;i<42;i++)b[i]=255;b[42]=2;for(i=44;i<60;i++)b[i]=255;
  e=session_command(s,50,1,b,64);
 }else{
  /* "iscan\0" + wl_iscan_params{version1,action,duration0,wl_scan_params}:
   * 6+8+64 bytes; START1/CONTINUE2 share the pinned wl_iw_iscan layout. */
  for(i=0;i<6;i++)b[i]=((const uint8_t*)"iscan")[i];
  b[6]=1;b[10]=mode?2U:1U;
  for(i=50;i<56;i++)b[i]=255;b[56]=2;for(i=58;i<74;i++)b[i]=255;
  e=session_command(s,263,1,b,78);
 }
 if(e)s->stats.scan_pending=0;return e;
}
int leo_wifi_session_iscan_results(struct leo_wifi_session *s,struct leo_wifi_scan_entry *out,uint32_t cap,uint32_t *count,uint32_t *status){
 uint8_t b[1500];uint32_t i,n,total,entries;int e;
 if(count)*count=0;if(status)*status=4U;
 if(!session_active(s)||!count||!status||(!out&&cap)||cap>64U)return -1;
 /* "iscanresults\0" + wl_iscan_results{status0,buflen,version0,count0}; the
  * reply replaces the request at byte0 (pinned wl_iw_iscan_get). */
 for(i=0;i<sizeof(b);i++)b[i]=0;for(i=0;i<13;i++)b[i]=((const uint8_t*)"iscanresults")[i];save_le32(b+17,sizeof(b));
 e=leo_wifi_session_ioctl(s,262,0,b,sizeof(b),&n,2000000U);if(e)return e;
 if(n<16U)return -18;
 *status=load_le32(b);total=load_le32(b+4);entries=load_le32(b+12);
 if(!entries)return 0;
 if(load_le32(b+8)!=108U||total<12U||total>n-4U)return -18;
 return scan_list(b+4,total,entries,out,cap,count);
}
int leo_wifi_session_snapshot(struct leo_wifi_session *s,struct leo_wifi_session_stats *stats,struct leo_wifi_report *report){
 if(!session_valid(s))return -1;
 s->stats.candidate_flags=(s->join_request_sent?1U:0U)|(s->ssid_ok?2U:0U)|(s->stats.raw_link?4U:0U)|(s->keyed?8U:0U)|
  ((s->keyed&&zero_mac(s->key_bssid))?16U:0U)|((s->ssid_ok&&s->stats.raw_link&&same_mac(s->bssid,s->link_bssid))?32U:0U)|
  ((s->keyed&&!zero_mac(s->key_bssid)&&same_mac(s->bssid,s->key_bssid))?64U:0U);
 s->stats.qualification_phase=s->qualification_phase;
 if(stats)*stats=s->stats;if(report)*report=s->report;return 0;
}
int leo_wifi_session_close(struct leo_wifi_session *s,struct leo_wifi_report *report){
 uint32_t saved;int result;
 if(!session_valid(s))return -1;
 if(s->stats.active){
  association_clear(s);s->stats.scan_pending=0;s->stats.enabled=0;s->stats.active=0;s->stats.dropped+=s->stats.tx_queued+s->stats.rx_queued;s->stats.tx_queued=s->stats.rx_queued=0;
  s->p.live_active=0;boot_cleanup(&s->p,s->stats.fault!=0);note_cleanup(&s->p,s->wire.runtime.cleanup_result);note_cleanup(&s->p,s->wire.boot.cleanup_result);
  saved=s->wire.rpc_status;cleanup(&s->p);s->wire.cleanup_rpc_status=s->wire.rpc_status;s->wire.rpc_status=saved;
  s->report.cleanup_result=s->wire.cleanup_result;s->report.cleanup_steps=s->wire.cleanup_steps;s->report.cleanup_rpc_status=s->wire.cleanup_rpc_status;
  s->report.boot.cleanup_result=s->wire.boot.cleanup_result;s->report.runtime.cleanup_result=s->wire.runtime.cleanup_result;
  s->report.elapsed_ns+=s->io.now_ns(s->io.cookie)-s->live_start;s->stats.cleanup_result=s->wire.cleanup_result;__sync_lock_release(&radio_lease);if(s->stats.link_up){s->stats.link_up=0;++s->stats.link_generation;}
 }
 result=s->stats.cleanup_result;if(report)*report=s->report;return result;
}

int leo_wifi_diag_requested(int present,int value){return present&&value==1;}
int leo_wifi_format_report(char *out,uint32_t cap,unsigned part,unsigned state,const struct leo_wifi_report *r){
 int n;if(!out||!cap||!r)return -1;
 if(part==0)n=snprintf(out,cap,"BOOTWIFI V=1 PART=0 STATE=%u RESULT=%d STAGE=%u CMD=%u STATUS=%08x RPC=%u ELAPSED_NS=%llu firmware=%s network=not-connected\n",state,r->result,r->stage,r->command,r->status,r->rpc_status,(unsigned long long)r->elapsed_ns,r->boot.version_valid?"responded":(r->boot.arm_release_attempted?"execution-attempted":(r->runtime.token_verified?"verified-in-reset":"not-loaded")));
 else if(part==1)n=snprintf(out,cap,"BOOTWIFI V=1 PART=1 STATE=%u OCR=%08x RCA=%08x CCCR=%02x CAPS=%02x CIS=%x F1CIS=%x F1MAX=%u VENDOR=%04x DEVICE=%04x CHIPID=%08x ALP=%02x IRQ=%u read-from-device-only\n",state,r->ocr,r->rca,r->cccr,r->caps,r->cis,r->f1cis,r->f1maxblock,r->vendor,r->device,r->chipid,r->alp,r->irq_level);
 else if(part==2)n=snprintf(out,cap,"BOOTWIFI V=1 PART=2 STATE=%u POWER_STEPS=%x CLEANUP=%d CLEANUP_STEPS=%x CLEANUP_RPC=%u SDCC1-identification=144000Hz/1bit PROFILE_HZ=%u WIDTH=%u CONFIRMED=%u CIS_MAX=%u %s;GPIO-low-is-not-rail-measurement\n",state,r->power_steps,r->cleanup_result,r->cleanup_steps,r->cleanup_rpc_status,r->bus_requested_hz,r->bus_width,r->bus_profile_valid,r->cis_max_dtr,r->boot.attempted?"explicit-boot-query/no-association-command":"no-firmware-execution/no-function2/no-RF-command");
 else if(part==3)n=snprintf(out,cap,"BOOTWIFI V=2 PART=3 STATE=%u B0=%u RESULT=%d REV=%u PKG=%u NCORE=%u SOC=%u READ=%u COUNT=%u CMD=%u STATUS=%08x RAM_KNOWN=%u RAM=%u RAM_INFO_VALID=%u RAM_INFO=%08x inventory-no-reset/no-firmware/no-function2\n",state,r->inventory_attempted,r->inventory_result,r->chip_revision,r->chip_package,r->advertised_cores,r->soc_type,r->inventory_reads,r->core_count,r->inventory_command,r->inventory_status,r->ram_known,r->ram_size,r->ram_coreinfo_valid,r->ram_coreinfo);
 else if(part<7U){unsigned base=(part-4U)*3U;const struct leo_wifi_core *a=&r->cores[base],*b=&r->cores[base+1U],*c=&r->cores[base+2U];
  n=snprintf(out,cap,"BOOTWIFI V=2 PART=%u STATE=%u CORE_BASE=%u [BASE,IDHI,TMLOW,ID,REV,VALID] [%08x,%08x,%08x,%x,%u,%u] [%08x,%08x,%08x,%x,%u,%u] [%08x,%08x,%08x,%x,%u,%u] observed-registers-only\n",part,state,base,a->base,a->id_high,a->tm_state_low,a->id,a->revision,a->valid,b->base,b->id_high,b->tm_state_low,b->id,b->revision,b->valid,c->base,c->id_high,c->tm_state_low,c->id,c->revision,c->valid);
 }
 else if(part==7U){unsigned i;uint32_t used;
  n=snprintf(out,cap,"BOOTWIFI V=3 PART=7 STATE=%u [INDEX,ADMATCH1,TMHIGH,VALID]",state);
  if(n<=0||(uint32_t)n>=cap)return -1;used=(uint32_t)n;
  for(i=0;i<LEO_WIFI_CORE_MAX;i++){
   n=snprintf(out+used,cap-used," [%u,%08x,%08x,%u]",i,r->cores[i].bridge_admatch1,r->cores[i].bridge_tmhigh,r->cores[i].bridge_valid&3U);
   if(n<=0||(uint32_t)n>=cap-used)return -1;used+=(uint32_t)n;
  }
  n=snprintf(out+used,cap-used," observed-OCP-registers-only\n");
  if(n<=0||(uint32_t)n>=cap-used)return -1;n+=(int)used;
 }
 else if(part==8U)n=snprintf(out,cap,"BOOTWIFI V=4 PART=8 STATE=%u PREPARE=%u RESULT=%d STEP=%u OPS=%u WRITES=%u ARM=%08x RAMSTATE=%08x RAM=%u RAMINFO=%08x INFO_VALID=%u FW_VERIFIED=%u NVRAM_VERIFIED=%u TOKEN_INVALID=%u TOKEN_VERIFIED=%u STOP_CLEANUP=%d ADDR=%08x CMD=%u STATUS=%08x %s\n",state,r->runtime.attempted,r->runtime.result,r->runtime.stage,r->runtime.operations,r->runtime.writes,r->runtime.arm_state,r->runtime.ram_state,r->runtime.ram_size,r->runtime.ram_coreinfo,r->runtime.ram_coreinfo_valid,r->runtime.firmware_verified,r->runtime.nvram_verified,r->runtime.token_invalidated,r->runtime.token_verified,r->runtime.cleanup_result,r->runtime.address,r->runtime.command,r->runtime.status,r->boot.arm_release_attempted?"ARM-release-attempted/see-PART9":"ARM-not-released/no-function2/no-network");
 else if(part==9U)n=snprintf(out,cap,"BOOTWIFI V=5 PART=9 STATE=%u BOOT=%u RESULT=%d STEP=%u ARM_TRY=%u ARM_UP=%u HT=%02x F2=%u F2CIS=%x F2MAX=%u PROTO=%u MAIL=%08x TX=%u RX=%u REQ=%u CDC=%08x VER_OK=%u MAC_OK=%u POLICY=%u CLEANUP=%d ADDR=%08x CMD=%u STATUS=%08x no-association/no-network\n",state,r->boot.attempted,r->boot.result,r->boot.stage,r->boot.arm_release_attempted,r->boot.arm_released,r->boot.ht_clock,r->boot.f2_ready,r->boot.f2_cis,r->boot.f2_maxblock,r->boot.protocol,r->boot.mailbox,r->boot.tx_frames,r->boot.rx_frames,r->boot.cdc_request,r->boot.cdc_status,r->boot.version_valid,r->boot.mac_valid,r->boot.mac_policy,r->boot.cleanup_result,r->boot.address,r->boot.command,r->boot.status);
 else if(part==10U){char version[128];unsigned i;for(i=0;i<127U&&r->boot.version[i];i++){unsigned char c=(unsigned char)r->boot.version[i];version[i]=c>=32U&&c<=126U?(char)c:'.';}version[i]=0;
  n=snprintf(out,cap,"BOOTWIFI V=5 PART=10 STATE=%u POLICY=%u CONFIG_MAC=%02x:%02x:%02x:%02x:%02x:%02x OBSERVED_MAC=%02x:%02x:%02x:%02x:%02x:%02x VER_OK=%u VERSION=%s; policy2=local-config-not-factory\n",state,r->boot.mac_policy,r->boot.configured_mac[0],r->boot.configured_mac[1],r->boot.configured_mac[2],r->boot.configured_mac[3],r->boot.configured_mac[4],r->boot.configured_mac[5],r->boot.mac[0],r->boot.mac[1],r->boot.mac[2],r->boot.mac[3],r->boot.mac[4],r->boot.mac[5],r->boot.version_valid,version);
 }
 else return -1;
 return n>0&&(uint32_t)n<cap?n:-1;
}
