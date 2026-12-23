/* Actual C transport core exercised with explicit RAM register I/O adapter.
 * No modem/DSP success is simulated: tests concern ring bytes and ownership. */
#include <assert.h>
#include <stdio.h>
#include <string.h>
#include "leo_audio_smd.h"
#include "leo_audio_dal.h"
static unsigned char mem[1048576];
static unsigned seq,last_payload,last_fence,published,kicks,reset_write,reset_read;
static unsigned last_publish,last_flag,last_kick;
static uint32_t load(uint32_t o){return mem[o]|(uint32_t)mem[o+1]<<8|(uint32_t)mem[o+2]<<16|(uint32_t)mem[o+3]<<24;}
static void store(uint32_t o,uint32_t n){for(unsigned i=0;i<4;i++)mem[o+i]=(uint8_t)(n>>(8*i));}
static uint32_t r32(void *p,uint32_t o){(void)p;assert(o+4<=sizeof(mem));return load(o);}
static void w32(void *p,uint32_t o,uint32_t n){(void)p;assert(o+4<=sizeof(mem));if(o==0x3010||o==0x3020){if(o==0x3010)assert(last_payload>0);assert(last_fence>last_payload);published++;last_publish=seq+1;}store(o,n);seq++;}
static void w8(void *p,uint32_t o,uint8_t n){(void)p;assert(o<sizeof(mem));if(o==0x3008||o==0x3009){assert(last_publish>last_flag);assert(last_fence>last_publish);last_flag=seq+1;}mem[o]=n;seq++;}
static void readbuf(void *p,uint32_t o,uint8_t *b,uint32_t n){(void)p;assert(o+n<=sizeof(mem));memcpy(b,mem+o,n);if(reset_read)store(0x3014,5);last_payload=++seq;}
static void writebuf(void *p,uint32_t o,const uint8_t *b,uint32_t n){(void)p;assert(o+n<=sizeof(mem));memcpy(mem+o,b,n);last_payload=++seq;if(reset_write)store(0x3014,5);}
static void fence(void *p){(void)p;last_fence=++seq;}
static void kick(void *p,uint32_t edge){(void)p;assert(edge==1);assert(last_flag>last_kick);assert(last_fence>last_flag);last_kick=++seq;kicks++;}
static struct leo_audio_smem_result discovery;
static leo_audio_smd_io io;
static leo_audio_smd_channel c;
static void setup(void){
 memset(mem,0,sizeof(mem));memset(&discovery,0,sizeof(discovery));
 seq=last_payload=last_fence=published=kicks=reset_write=reset_read=0;
 last_publish=last_flag=last_kick=0;
 struct leo_audio_smem_channel *d=&discovery.channels[0];
 d->cid=43;d->ctype=1;d->layout=2;d->send_state_offset=0x3000;d->recv_state_offset=0x3014;
 d->send_fifo_offset=0x4000;d->recv_fifo_offset=0x5000;d->fifo_size=1024;
 io=(leo_audio_smd_io){0,sizeof(mem),r32,w32,w8,readbuf,writebuf,fence,kick};
 store(0x3000,2);store(0x3014,2);
 assert(leo_audio_smd_bind(&c,&discovery,0,&io)==0);
}
static void message(uint8_t *b,uint32_t len){memset(b,0,len);b[0]=(uint8_t)len;b[1]=(uint8_t)(len>>8);b[2]=0x11;b[7]=0x81;for(unsigned i=16;i<len;i++)b[i]=(uint8_t)i;}
static void ringput(uint32_t base,uint32_t at,const uint8_t *b,uint32_t n){for(unsigned i=0;i<n;i++)mem[base+((at+i)&1023)]=b[i];}
static void ringcheck(uint32_t base,uint32_t at,const uint8_t *b,uint32_t n){for(unsigned i=0;i<n;i++)assert(mem[base+((at+i)&1023)]==b[i]);}
int main(int argc,char **argv){
 assert(argc==2);const char *test=argv[1];uint8_t b[528],out[528];uint32_t n=0xdead;
 setup();message(b,116);
 if(!strcmp(test,"wrapped_tx")){
  store(0x3010,1010);store(0x300c,900);
  assert(leo_audio_smd_send(&c,b,116)==0);ringcheck(0x4000,1010,b,116);
  assert(load(0x3010)==102&&mem[0x3008]==1&&published==1&&kicks==1);
 }else if(!strcmp(test,"backpressure")){
  store(0x3010,900);store(0x300c,0); /* Only123 free; max frame124 cannot fit. */
  message(b,124);assert(leo_audio_smd_send(&c,b,124)==1);
  assert(load(0x3010)==900&&!published&&!kicks&&last_payload==0);
  message(b,123);assert(leo_audio_smd_send(&c,b,123)==0);assert(load(0x3010)==1023);
 }else if(!strcmp(test,"wrapped_rx")){
  message(b,84);store(0x3020,1000);store(0x3024,60);ringput(0x5000,1000,b,84);
  assert(leo_audio_smd_receive(&c,out,sizeof(out),&n)==0);assert(n==84&&!memcmp(out,b,84));
  assert(load(0x3020)==60&&mem[0x3009]==1&&published==1&&kicks==1);
 }else if(!strcmp(test,"wrapped_header_rx")){
  message(b,528);store(0x3020,1016);store(0x3024,520);ringput(0x5000,1016,b,528);
  assert(leo_audio_smd_receive(&c,out,sizeof(out),&n)==0);assert(n==528&&!memcmp(out,b,528));
  assert(load(0x3020)==520&&published==1&&kicks==1);
 }else if(!strcmp(test,"dal_roundtrip")){
  leo_audio_dal_client client;uint32_t used=0;
  assert(leo_audio_dal_init(&client,0x1234)==0);
  assert(leo_audio_dal_attach_ex(&client,0x02000028,(const uint8_t *)"AudioQdsp",9,100,50,b,528,&n)==0);
  assert(leo_audio_smd_send(&c,b,n)==0);ringcheck(0x4000,0,b,116);
  /* Explicit protocol fixture, not genuine DSP processing or playback. */
  memset(b,0,84);b[0]=84;b[2]=0x11;b[7]=0x81;
  b[8]=0x10;b[11]=0xd5;b[12]=0x34;b[13]=0x12;
  ringput(0x5000,0,b,84);store(0x3024,84);
  assert(leo_audio_smd_receive(&c,out,sizeof(out),&n)==0);
  assert(leo_audio_dal_receive(&client,out,n,110,&used)==0);
  assert(used==84&&client.phase==LEO_DAL_READY&&client.remote==0xd5000010);
 }else if(!strcmp(test,"partial_rx")){
  message(b,84);ringput(0x5000,0,b,84);
  for(unsigned available=0;available<84;available++){
   store(0x3024,available);n=9;assert(leo_audio_smd_receive(&c,out,sizeof(out),&n)==1);
   assert(n==0&&load(0x3020)==0&&!published&&!kicks);
  }
  store(0x3024,84);assert(leo_audio_smd_receive(&c,out,83,&n)==-2);
  assert(n==0&&load(0x3020)==0&&!published&&!kicks);
  assert(leo_audio_smd_receive(&c,out,84,&n)==0&&n==84);
 }else if(!strcmp(test,"coalesced_rx")){
  message(b,84);ringput(0x5000,0,b,84);ringput(0x5000,84,b,84);store(0x3024,168);
  assert(leo_audio_smd_receive(&c,out,sizeof(out),&n)==0&&n==84&&load(0x3020)==84);
  assert(leo_audio_smd_receive(&c,out,sizeof(out),&n)==0&&n==84&&load(0x3020)==168);
 }else if(!strcmp(test,"invalid_head_tail")){
  for(unsigned which=0;which<4;which++){
   setup();store(0x3000+((uint32_t[]){12,16,32,36})[which],1024);
   assert(leo_audio_smd_send(&c,b,116)==-3);assert(!published&&!kicks&&last_payload==0);
  }
 }else if(!strcmp(test,"peer_reset_tx")){
  reset_write=1;assert(leo_audio_smd_send(&c,b,116)==-4);
  assert(!published&&!kicks&&load(0x3010)==0);
  reset_write=0;store(0x3014,2);assert(leo_audio_smd_send(&c,b,116)==-4);
 }else if(!strcmp(test,"peer_reset_rx")){
  message(b,84);ringput(0x5000,0,b,84);store(0x3024,84);reset_read=1;
  assert(leo_audio_smd_receive(&c,out,sizeof(out),&n)==-4);
  assert(!published&&!kicks&&load(0x3020)==0&&n==0);
 }else if(!strcmp(test,"bad_frame")){
  b[2]=0x12;assert(leo_audio_smd_send(&c,b,116)==-1);assert(last_payload==0&&!published);
  setup();message(b,84);b[0]=15;ringput(0x5000,0,b,84);store(0x3024,84);
  assert(leo_audio_smd_receive(&c,out,sizeof(out),&n)==-3);assert(!published&&!kicks&&n==0);
 }else if(!strcmp(test,"closed_channel")){
  store(0x3014,0);assert(leo_audio_smd_send(&c,b,116)==-4);assert(!published&&!kicks&&!last_payload);
 }else if(!strcmp(test,"bind_bounds")){
  struct leo_audio_smem_channel *d=&discovery.channels[0];
  d->fifo_size=1000;assert(leo_audio_smd_bind(&c,&discovery,0,&io)==-1);
  setup();d=&discovery.channels[0];d->recv_fifo_offset=0xfffffff0;assert(leo_audio_smd_bind(&c,&discovery,0,&io)==-1);
  setup();d=&discovery.channels[0];d->recv_fifo_offset=d->send_fifo_offset;assert(leo_audio_smd_bind(&c,&discovery,0,&io)==-1);
  setup();d=&discovery.channels[0];d->send_state_offset=0x3001;assert(leo_audio_smd_bind(&c,&discovery,0,&io)==-1);
  setup();assert(leo_audio_smd_bind(&c,&discovery,2,&io)==-1);
  setup();io.fence=0;assert(leo_audio_smd_bind(&c,&discovery,0,&io)==-1);
 }else assert(!"unknown test");
 printf("%s OK\n",test);return 0;
}
