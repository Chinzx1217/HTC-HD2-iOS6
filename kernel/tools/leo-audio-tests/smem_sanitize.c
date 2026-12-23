/* Host-only ASan/UBSan driver. No MMIO or transport callbacks. */
#include "leo_audio_smem.h"
#include <assert.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#define SIZE 1048576U
static int all_zero(const void *p,size_t n)
{const unsigned char *b=p;size_t i;for(i=0;i<n;i++)if(b[i])return 0;return 1;}
int main(int argc,char **argv)
{
 FILE *f;unsigned char *seed,*data,*before;struct leo_audio_smem_result result;
 size_t sizes[]={0,1,16,0x20cf,0xd1c8,1048575};size_t i,n;uint32_t random=0x12345678U;
 assert(argc==2);f=fopen(argv[1],"rb");assert(f);
 seed=malloc(SIZE);data=malloc(SIZE+1U);before=malloc(SIZE);assert(seed&&data&&before);
 assert(fread(seed,1,SIZE,f)==SIZE);assert(fgetc(f)==EOF);fclose(f);
 for(i=0;i<sizeof(sizes)/sizeof(sizes[0]);i++){
  unsigned char *small=malloc(sizes[i]?sizes[i]:1U);assert(small);
  if(sizes[i])memcpy(small,seed,sizes[i]);
  memset(&result,0xa5,sizeof(result));
  assert(leo_audio_smem_discover(small,sizes[i],&result)==LEO_AUDIO_SMEM_TRUNCATED);
  assert(all_zero(&result,sizeof(result)));free(small);
 }
 /* Deliberately unaligned: exercises byte decoding under UBSan. */
 memcpy(data+1,seed,SIZE);
 assert(leo_audio_smem_discover(data+1,SIZE,&result)==0);
 assert(result.channels[0].cid==43&&result.channels[1].cid==48&&result.channels[2].cid==2);
 /* Adversarial independent metadata changes, including arbitrary TOC entries.
  * A structurally acceptable change may succeed; every accepted result must
  * still describe bounded rings. All rejected results must be empty.
  */
 for(n=0;n<2048U;n++){
  size_t at;int rc;
  memcpy(data+1,seed,SIZE);
  random=random*1664525U+1013904223U;
  at=(n%2U)?(0xd0U+(random%8192U)):(0xd1c8U+(random%2048U));
  data[at+1]^=(unsigned char)(1U<<(n%8U));
  memcpy(before,data+1,SIZE);memset(&result,0xa5,sizeof(result));
  rc=leo_audio_smem_discover(data+1,SIZE,&result);
  assert(!memcmp(before,data+1,SIZE));
  if(rc)assert(all_zero(&result,sizeof(result)));
  else for(i=0;i<3U;i++){
   const struct leo_audio_smem_channel *c=&result.channels[i];
   assert(c->cid<64U&&c->fifo_size>0U);
   assert(c->send_fifo_offset<=SIZE&&c->fifo_size<=SIZE-c->send_fifo_offset);
   assert(c->recv_fifo_offset<=SIZE&&c->fifo_size<=SIZE-c->recv_fifo_offset);
   assert(c->send_head<c->fifo_size&&c->send_tail<c->fifo_size);
   assert(c->recv_head<c->fifo_size&&c->recv_tail<c->fifo_size);
  }
 }
 free(seed);free(data);free(before);puts("SMEM ASan/UBSan: bounded truncated allocations + 2048 metadata mutations passed");
 return 0;
}
