#ifndef LEO_NATIVE_BGRA_FRAMEBUFFER_H
#define LEO_NATIVE_BGRA_FRAMEBUFFER_H
#include <stdint.h>
/* HtcLeoPkg ReconfigFb(32), MDP31 Linux DMA fields: MSB alignment,
 * RGB packing (little-endian B,G,R,X), dither, LCDC, XRGB8888, 8-bit output. */
#define LEO_FB_WIDTH 480U
#define LEO_FB_HEIGHT 800U
#define LEO_FB_ROW 1920U
#define LEO_FB_BYTES 1536000U
#define LEO_FB_CONFIG 0x051021bfU
#define LEO_FB_SMI_LOW 0x03800000U
#define LEO_FB_SMI_HIGH 0x03b00000U
typedef struct {void *context;uint32_t (*read)(void *,uint32_t);void (*write)(void *,uint32_t,uint32_t);void (*fence)(void *);} LeoFramebufferIO;
/* Before console publication, with caller IRQ exclusion and full SMI mapping.
 * No source image conversion. Keep inherited timing/size/XY and boot contract.
 * On readback failure restore the old tuple before the early fatal painter. */
static int leo_framebuffer_switch_bgra(const LeoFramebufferIO *io,volatile uint32_t *pixels,uint32_t physical,uint32_t bytes)
{
 if(!io||!io->read||!io->write||!io->fence||!pixels||bytes<LEO_FB_BYTES||(physical&3U)||physical<LEO_FB_SMI_LOW||(uint64_t)physical+LEO_FB_BYTES>LEO_FB_SMI_HIGH)return 0;
 uint32_t cfg=io->read(io->context,0x90000),addr=io->read(io->context,0x90008),stride=io->read(io->context,0x9000c),en=io->read(io->context,0xe0000);
 if((cfg&0x06003f80U)!=0x02002100U||addr!=physical||stride!=960U||io->read(io->context,0x90004)!=((800U<<16)|480U)||io->read(io->context,0x90010)!=0U||en!=1U)return 0;
 io->write(io->context,0xe0000,0);io->fence(io->context);
 if(io->read(io->context,0xe0000)!=0U){
  /* No format has changed: do not reprogram live DMA on a failed stop. */
  io->write(io->context,0xe0000,en);io->fence(io->context);return 0;
 }
 for(unsigned i=0;i<LEO_FB_BYTES/4U;i++)pixels[i]=0;
 io->fence(io->context);
 io->write(io->context,0x90000,LEO_FB_CONFIG);
 io->write(io->context,0x9000c,LEO_FB_ROW);
 io->write(io->context,0x90008,physical);io->fence(io->context);
 if(io->read(io->context,0x90000)!=LEO_FB_CONFIG||io->read(io->context,0x9000c)!=LEO_FB_ROW||io->read(io->context,0x90008)!=physical)goto restore;
 io->write(io->context,0xe0000,1);io->fence(io->context);
 if(io->read(io->context,0xe0000)==1U)return 1;
restore:
 io->write(io->context,0xe0000,0);io->fence(io->context);
 io->write(io->context,0x90000,cfg);io->write(io->context,0x9000c,stride);io->write(io->context,0x90008,addr);io->fence(io->context);
 io->write(io->context,0xe0000,en);io->fence(io->context);return 0;
}
#endif
