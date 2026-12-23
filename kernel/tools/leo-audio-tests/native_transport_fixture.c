/* Real read-only observer + real SMEM parser; host RAM models the mapping.
 * No platform writes, SMD opens, DAL replies, or playback are generated. */
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include "leo_audio_native_transport.h"
#define SIZE 1048576U
static uint8_t mapping[SIZE],first[SIZE],second[SIZE];
static unsigned copies,fences,mode,trace_count;
static char trace[64];
static leo_audio_native_transport watch;
static uint32_t get(uint32_t off){return mapping[off]|(uint32_t)mapping[off+1]<<8|(uint32_t)mapping[off+2]<<16|(uint32_t)mapping[off+3]<<24;}
static void put(uint32_t off,uint32_t v){for(unsigned i=0;i<4;i++)mapping[off+i]=(uint8_t)(v>>(i*8));}
static int copy_mapping(void *context,uint32_t off,uint8_t *out,uint32_t n){
 (void)context;assert(off==0&&n==SIZE);assert(trace_count<sizeof(trace));trace[trace_count++]='C';copies++;
 if(mode==4U&&copies==2U)return -1;
 memcpy(out,mapping,n);
 if(copies==1U){
  if(mode==1U)put(0x50,get(0x50)+1U);
  if(mode==2U)put(53544U+4U,get(53544U+4U)|0x40U);
  if(mode==3U)leo_audio_native_transport_invalidate(&watch,LEO_NATIVE_OWNER_RESET);
  if(mode==5U){put(114944U+16U,4);put(114964U+16U,8);}
  if(mode==6U){uint32_t old=get(53544U+4U);put(53544U+4U,old|0x40U);put(53544U+4U,old);}
 }
 return 0;
}
static void fence_mapping(void *context){(void)context;assert(trace_count<sizeof(trace));trace[trace_count++]='F';fences++;}
static leo_audio_native_transport_io io;
static leo_audio_native_observation out;
static int observe(void){return leo_audio_native_transport_observe(&watch,&io,first,second,SIZE,&out);}
static int zeros(const void *p,size_t n){const uint8_t *b=p;for(size_t i=0;i<n;i++)if(b[i])return 0;return 1;}
static void reset_watch(void){leo_audio_native_transport_init(&watch);copies=fences=mode=trace_count=0;memset(trace,0,sizeof(trace));memset(&out,0xa5,sizeof(out));}
int main(int argc,char **argv){
 FILE *f;const char *name;assert(argc==3);name=argv[1];f=fopen(argv[2],"rb");assert(f);
 assert(fread(mapping,1,SIZE,f)==SIZE);assert(fgetc(f)==EOF);fclose(f);
 io=(leo_audio_native_transport_io){0,SIZE,copy_mapping,fence_mapping};reset_watch();
 if(!strcmp(name,"capture")){
  assert(observe()==LEO_NATIVE_OBSERVED);assert(copies==2&&fences>=3);
  assert(out.discovery.channels[0].cid==43&&out.discovery.channels[1].cid==48);
  assert(out.smsm_offset==53544U&&out.smsm_size==32U);
  /* Historical fixture is local CLOSED/remote OPENING, not ready or ACK. */
  assert(out.discovery.channels[0].send_state==0&&out.discovery.channels[0].recv_state==1);
 }else if(!strcmp(name,"indices_move")){
  mode=5;assert(observe()==LEO_NATIVE_OBSERVED);
  assert(out.discovery.channels[0].send_head==4&&out.discovery.channels[0].recv_head==8);
 }else if(!strcmp(name,"unstable")){
  mode=1;assert(observe()==LEO_NATIVE_UNSTABLE);assert(zeros(&out,sizeof(out)));
  unsigned before=copies;mode=0;assert(observe()==LEO_NATIVE_INVALIDATED&&copies==before);
 }else if(!strcmp(name,"reset_marker")){
  mode=2;assert(observe()==LEO_NATIVE_PEER_RESET);assert(zeros(&out,sizeof(out)));
 }else if(!strcmp(name,"owner_notice")){
  mode=3;assert(observe()==LEO_NATIVE_INVALIDATED);assert(zeros(&out,sizeof(out)));
  unsigned before=copies;assert(observe()==LEO_NATIVE_INVALIDATED&&copies==before);
 }else if(!strcmp(name,"copy_failure")){
  mode=4;assert(observe()==LEO_NATIVE_IO_ERROR);assert(zeros(&out,sizeof(out)));
  unsigned before=copies;assert(observe()==LEO_NATIVE_INVALIDATED&&copies==before);
 }else if(!strcmp(name,"layout_changed")){
  assert(observe()==0);put(0x50,get(0x50)+1U);memset(&out,0xa5,sizeof(out));
  assert(observe()==LEO_NATIVE_EPOCH_LOST&&zeros(&out,sizeof(out)));
 }else if(!strcmp(name,"channel_close")){
  put(114944U,2);put(114964U,2);assert(observe()==0);
  put(114964U,0);assert(observe()==LEO_NATIVE_EPOCH_LOST&&zeros(&out,sizeof(out)));
  put(114964U,2);unsigned before=copies;assert(observe()==LEO_NATIVE_INVALIDATED&&copies==before);
 }else if(!strcmp(name,"smsm_layout")){
  put(0xd0U+85U*16U+8U,16);assert(observe()==LEO_NATIVE_LAYOUT&&zeros(&out,sizeof(out)));
 }else if(!strcmp(name,"smsm_bounds")){
  put(0xd0U+85U*16U+4U,0xfffffff8U);assert(observe()==LEO_NATIVE_LAYOUT&&zeros(&out,sizeof(out)));
 }else if(!strcmp(name,"smsm_overlap")){
  put(0xd0U+85U*16U+4U,114944U);assert(observe()==LEO_NATIVE_LAYOUT&&zeros(&out,sizeof(out)));
 }else if(!strcmp(name,"missing_channel")){
  put(0xd1c8U+43U*32U+28U,0);assert(observe()==LEO_NATIVE_LAYOUT&&zeros(&out,sizeof(out)));
 }else if(!strcmp(name,"invalid_arguments")){
  assert(leo_audio_native_transport_observe(&watch,&io,first,first,SIZE,&out)==LEO_NATIVE_INVALID);
  assert(leo_audio_native_transport_observe(&watch,&io,first,second,SIZE-1,&out)==LEO_NATIVE_INVALID);
  io.copy=0;assert(observe()==LEO_NATIVE_INVALID);io.copy=copy_mapping;
  io.fence=0;assert(observe()==LEO_NATIVE_INVALID);io.fence=fence_mapping;
  io.span=SIZE-1;assert(observe()==LEO_NATIVE_INVALID);
  assert(!copies&&!fences);
 }else if(!strcmp(name,"mapping_owner_changed")){
  assert(observe()==0);unsigned before=copies;io.context=(void *)(uintptr_t)1;
  assert(observe()==LEO_NATIVE_EPOCH_LOST&&copies==before&&zeros(&out,sizeof(out)));
 }else if(!strcmp(name,"invalid_owner_span_latches")){
  assert(observe()==0);unsigned before=copies;io.span=SIZE-1U;
  assert(observe()==LEO_NATIVE_EPOCH_LOST&&copies==before&&zeros(&out,sizeof(out)));
  io.span=SIZE;memset(&out,0xa5,sizeof(out));
  assert(observe()==LEO_NATIVE_INVALIDATED&&copies==before&&zeros(&out,sizeof(out)));
 }else if(!strcmp(name,"null_callbacks_clear_output")){
  assert(observe()==0);unsigned before=copies;io.copy=0;
  assert(observe()<0&&copies==before&&zeros(&out,sizeof(out)));
  io.copy=copy_mapping;assert(observe()==LEO_NATIVE_INVALIDATED&&copies==before);
  reset_watch();assert(observe()==0);before=copies;io.fence=0;
  assert(observe()<0&&copies==before&&zeros(&out,sizeof(out)));
  io.fence=fence_mapping;assert(observe()==LEO_NATIVE_INVALIDATED&&copies==before);
 }else if(!strcmp(name,"copy_fence_order")){
  assert(observe()==0);assert(trace_count==5U&&!memcmp(trace,"FCFCF",5));
  assert(observe()==0);assert(trace_count==10U&&!memcmp(trace,"FCFCFFCFCF",10));
 }else if(!strcmp(name,"unsafe_alias_no_clear")){
  assert(observe()==0);unsigned before=copies;leo_audio_native_transport saved=watch;
  io.copy=0;
  assert(leo_audio_native_transport_observe(&watch,&io,first,second,SIZE,&watch.baseline)==LEO_NATIVE_INVALID);
  assert(!memcmp(&watch,&saved,sizeof(watch))&&copies==before);
 }else if(!strcmp(name,"pointer_wrap_no_access")){
  assert(observe()==0);unsigned before=copies;leo_audio_native_observation saved=out;
  assert(leo_audio_native_transport_observe(&watch,&io,(uint8_t *)(uintptr_t)(UINTPTR_MAX-8U),second,SIZE,&out)==LEO_NATIVE_INVALID);
  assert(copies==before&&!memcmp(&out,&saved,sizeof(out)));
 }else if(!strcmp(name,"explicit_invalidation")){
  assert(observe()==0);leo_audio_native_transport_invalidate(&watch,LEO_NATIVE_OWNER_MAPPING);
  unsigned before=copies;assert(observe()==LEO_NATIVE_INVALIDATED&&copies==before&&zeros(&out,sizeof(out)));
 }else if(!strcmp(name,"unobserved_reset_limit")){
  mode=6;assert(observe()==LEO_NATIVE_OBSERVED);
  /* Both copies match despite an intervening reset: observational success
   * cannot certify a firmware epoch. The API exports no write/kick adapter. */
  assert(out.discovery.channels[0].send_state==0&&out.discovery.channels[0].recv_state==1);
 }else assert(!"unknown case");
 printf("%s OK (observational only)\n",name);return 0;
}
