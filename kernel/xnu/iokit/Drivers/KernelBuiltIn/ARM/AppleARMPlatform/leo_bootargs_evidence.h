#ifndef LEO_BOOTARGS_EVIDENCE_H
#define LEO_BOOTARGS_EVIDENCE_H
#include <stdint.h>
#include "leo_wifi_boot_gate.h"
#if defined(KERNEL)
#include <libkern/libkern.h>
#else
#include <stdio.h>
#endif
/* boot_args.CommandLine is 256 bytes. Never scan beyond that storage.
 * Hex retains quotes/control bytes exactly and cannot inject log records. */
#define LEO_BOOTARGS_BYTES 256U
struct leo_bootargs_evidence {
 uint32_t reached,length,truncated,present,mode;
 int value;
 uint8_t bytes[LEO_BOOTARGS_BYTES];
};
static inline void leo_bootargs_capture(struct leo_bootargs_evidence *e,const char *args,int present,int value){
 unsigned n=0;
 e->reached=1;e->present=present!=0;e->value=value;e->truncated=0;
 e->mode=leo_wifi_boot_mode(present,value,0,0);
 for(unsigned i=0;i<LEO_BOOTARGS_BYTES;i++)e->bytes[i]=0;
 if(args)while(n<LEO_BOOTARGS_BYTES&&args[n]){e->bytes[n]=(uint8_t)args[n];n++;}
 e->length=n;e->truncated=n==LEO_BOOTARGS_BYTES;
}
static inline int leo_bootargs_format(char *out,uint32_t cap,unsigned part,const struct leo_bootargs_evidence *e){
 static const char digits[]="0123456789abcdef";
 char hex[257];unsigned start=part*128U,n=0,end;int bytes;
 if(!out||!cap||!e||part>=2||e->length>LEO_BOOTARGS_BYTES)return -1;
 end=e->length;if(end>start+128U)end=start+128U;
 for(unsigned i=start;i<end;i++){hex[n++]=digits[e->bytes[i]>>4];hex[n++]=digits[e->bytes[i]&15];}
 hex[n]=0;
 bytes=snprintf(out,cap,"BOOTARGS V=1 PART=%u MODE=%s REACHED=%u PRESENT=%u VALUE=%d LEN=%u TRUNCATED=%u OFFSET=%u HEX=%s\n",
  part,leo_wifi_boot_mode_name(e->mode),e->reached,e->present,e->value,e->length,e->truncated,start,hex);
 return bytes>0&&(uint32_t)bytes<cap?bytes:-1;
}
#endif
