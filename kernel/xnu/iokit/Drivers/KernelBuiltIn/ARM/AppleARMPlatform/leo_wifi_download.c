/* Pure BCM4329 download planning, with no transport or native worker hook.
 * Pinned HTC Linux dhd_sdio.c:1643-1690,2366-2445,5480-5610; sbsdio.h:133-135.
 * bcmsdh.c:554-569 sets the four-byte F1 access flag; lower transport rounds
 * transfers to four bytes. Pinned sdio_io.c:188-193 also bounds byte-mode
 * count by the advertised function maximum (the acquired phone reports64). Only aligned image lengths/offsets are accepted.
 * Plans are structural checks, never proof of firmware/calibration provenance
 * or permission to execute a plan. See tools/wifi-tests/README.md. */
#include "leo_wifi_download.h"
#if defined(KERNEL)
#include <libkern/libkern.h>
#else
#include <string.h>
#endif
#define ENUM_BASE 0x18000000U
#define WINDOW_SIZE 0x8000U
#define NVRAM_LIMIT 2048U

static int mac_valid(const uint8_t *m){
 static const uint8_t placeholder[6]={0,0x11,0x22,0x33,0x44,0x55};
 unsigned i;uint8_t any=0;
 if(!m||(m[0]&1U))return 0;
 for(i=0;i<6;i++)any|=m[i];
 return any&&memcmp(m,placeholder,6)!=0;
}
static int hex_digit(uint8_t c){
 if(c>='0'&&c<='9')return c-'0';
 if(c>='a'&&c<='f')return c-'a'+10;
 if(c>='A'&&c<='F')return c-'A'+10;
 return -1;
}
static int nvram_valid(const uint8_t *v,uint32_t n,const uint8_t *mac){
 uint32_t pos=0,found=0;
 if(!v||n<2U||n>=NVRAM_LIMIT||v[n-1U]||v[n-2U]||!mac_valid(mac))return 0;
 while(pos<n-1U){
  uint32_t end=pos,eq=pos,i;
  while(end<n&&v[end]){
   if(v[end]<32U||v[end]>126U||v[end]=='#')return 0;
   ++end;
  }
  if(end==pos||end>=n-1U)return 0;
  while(eq<end&&v[eq]!='=')++eq;
  if(eq==pos||eq==end||eq+1U==end)return 0;
  if(eq-pos==7U&&!memcmp(v+pos,"macaddr",7)){
   uint8_t parsed[6];
   if(++found!=1U||end-eq!=18U)return 0;
   for(i=0;i<6;i++){
    int a=hex_digit(v[eq+1U+i*3U]),b=hex_digit(v[eq+2U+i*3U]);
    if(a<0||b<0||(i<5U&&v[eq+3U+i*3U]!=':'))return 0;
    parsed[i]=(uint8_t)((a<<4)|b);
   }
   if(!mac_valid(parsed)||memcmp(parsed,mac,6))return 0;
  }
  pos=end+1U;
 }
 return found==1U&&pos==n-1U;
}
/* Same revision-specific sizing facts as the read-only inventory decoder. */
static int ram_matches(uint32_t revision,uint32_t info,uint32_t measured){
 uint32_t banks=(info>>4)&15U,bsz=info&15U,last=(info>>20)&15U;uint64_t bytes;
 if(revision==0U)bytes=1ULL<<(16U+bsz);
 else if(revision<3U)bytes=(1ULL<<(14U+bsz))*banks;
 else {
  if(last&&!banks)return 0;
  bytes=(1ULL<<(14U+bsz))*(banks-(last?1U:0U));
  if(last)bytes+=1ULL<<(13U+last);
 }
 return bytes&&bytes<=ENUM_BASE&&bytes==measured;
}
static int report_valid(const struct leo_wifi_report *r){
 uint32_t i,j,arm_count=0,ram_count=0,sdio_count=0,cc_count=0,ram_index=0;
 if(!r||r->stage!=11U||r->result||r->cleanup_result||!r->inventory_attempted||r->inventory_result||
    !r->ram_known||!r->ram_coreinfo_valid||!r->ram_size||
    r->f1maxblock<4U||r->f1maxblock>2048U||
    r->soc_type||r->soc_type!=(r->chipid>>28)||(r->chipid&0xffffU)!=0x4329U||
    r->chip_revision!=((r->chipid>>16)&15U)||r->chip_package!=((r->chipid>>20)&15U)||
    r->advertised_cores!=((r->chipid>>24)&15U)||!r->core_count||
    r->core_count>LEO_WIFI_CORE_MAX||r->core_count!=r->advertised_cores)return 0;
 for(i=0;i<r->core_count;i++){
  const struct leo_wifi_core *c=&r->cores[i];
  if((c->valid&3U)!=3U||c->base<ENUM_BASE||c->base>ENUM_BASE+0xff000U||
     (c->base&0xfffU)||(c->id_high>>16)!=0x4243U||c->id<0x800U||c->id>0x834U||
     c->id!=((c->id_high&0x8ff0U)>>4)||
     c->revision!=(((c->id_high&0x7000U)>>8)|(c->id_high&15U)))return 0;
  for(j=0;j<i;j++)if(c->base==r->cores[j].base)return 0;
  if(c->id==0x800U)++cc_count;
  if(c->id==0x825U||c->id==0x82aU){++arm_count;if(!(c->tm_state_low&1U))return 0;}
  if(c->id==0x80eU){++ram_count;ram_index=i;}
  if(c->id==0x829U||c->id==0x80dU)++sdio_count;
 }
 if(cc_count!=1U||arm_count!=1U||ram_count!=1U||sdio_count!=1U||r->cores[0].id!=0x800U||
    r->cores[0].base!=ENUM_BASE||
    (r->cores[0].revision!=4U&&r->cores[0].revision<6U)||
    (r->cores[ram_index].tm_state_low&0x10007U)!=0x10000U)return 0;
 return ram_matches(r->cores[ram_index].revision,r->ram_coreinfo,r->ram_size);
}
static int layout_valid(const struct leo_wifi_download_layout *p){
 uint32_t words;
 if(!p||p->ram_size<4U||p->ram_size>ENUM_BASE||(p->ram_size&3U)||
    p->f1_max_block<4U||p->f1_max_block>2048U||
    !p->firmware_size||(p->firmware_size&3U)||p->nvram_size<2U||p->nvram_size>=NVRAM_LIMIT||
    p->nvram_padded!=((p->nvram_size+3U)&~3U)||
    p->nvram_padded>p->ram_size-4U||p->token_address!=p->ram_size-4U||
    p->nvram_address!=p->token_address-p->nvram_padded||
    p->firmware_size>p->nvram_address)return 0;
 words=p->nvram_padded/4U;
 return p->length_token==((~words<<16)|(words&0xffffU));
}
int leo_wifi_download_plan(const struct leo_wifi_report *r,uint32_t firmware_size,
 const uint8_t *vars,uint32_t size,const uint8_t sourced_mac[6],struct leo_wifi_download_layout *out){
 struct leo_wifi_download_layout p;
 if(!out)return -1;
 memset(out,0,sizeof(*out));
 if(!report_valid(r)||!nvram_valid(vars,size,sourced_mac))return -1;
 p.ram_size=r->ram_size;p.f1_max_block=r->f1maxblock;p.firmware_size=firmware_size;p.nvram_size=size;
 p.nvram_padded=(size+3U)&~3U;
 if(p.ram_size<4U||p.nvram_padded>p.ram_size-4U)return -1;
 p.token_address=p.ram_size-4U;p.nvram_address=p.token_address-p.nvram_padded;
 {uint32_t words=p.nvram_padded/4U;p.length_token=(~words<<16)|(words&0xffffU);}
 if(!layout_valid(&p))return -1;
 *out=p;return 0;
}
int leo_wifi_download_segment(const struct leo_wifi_download_layout *p,unsigned region,
 uint32_t offset,struct leo_wifi_download_span *out){
 uint32_t start,length,address,count,remaining,byte_limit;
 if(!out)return -1;
 memset(out,0,sizeof(*out));
 if(!layout_valid(p))return -1;
 if(region==LEO_WIFI_DOWNLOAD_FIRMWARE){start=0;length=p->firmware_size;}
 else if(region==LEO_WIFI_DOWNLOAD_NVRAM){start=p->nvram_address;length=p->nvram_padded;}
 else if(region==LEO_WIFI_DOWNLOAD_TOKEN){start=p->token_address;length=4U;}
 else return -1;
 if(offset>length||(offset&3U))return -1;
 if(offset==length)return 0;
 address=start+offset;remaining=length-offset;
 count=WINDOW_SIZE-(address&(WINDOW_SIZE-1U));
 if(count>remaining)count=remaining;
 /* Four-byte access: largest aligned byte-mode count below special512. */
 byte_limit=p->f1_max_block&~3U;
 if(byte_limit>508U)byte_limit=508U;
 if(count>byte_limit)count=byte_limit;
 out->address=address;out->length=count;out->window=address&~(WINDOW_SIZE-1U);
 out->cmd53_argument=(1U<<31)|(1U<<28)|(1U<<26)|(((address&0x7fffU)|0x8000U)<<9)|count;
 return 1;
}
