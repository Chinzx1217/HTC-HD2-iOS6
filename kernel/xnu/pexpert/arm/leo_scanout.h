#ifndef LEO_SCANNED_CPU_FRAME_H
#define LEO_SCANNED_CPU_FRAME_H
#include <stdint.h>
static int leo_scanout_geometry_for_source(uint32_t bytes,uint32_t row,uint32_t format,
                                           uint32_t width,uint32_t height)
{
 if(!((width==320U&&height==480U)||(width==480U&&height==800U)))return 0;
 uint64_t active=(uint64_t)(height-1U)*row+(uint64_t)width*4U;
 return (format==0x42475241U||format==0x52474241U)&&row>=width*4U&&row<=16384U&&!(row&3U)&&active<=bytes&&bytes<=16U*1024U*1024U;
}
static int leo_scanout_geometry(uint32_t bytes,uint32_t row,uint32_t format)
{return leo_scanout_geometry_for_source(bytes,row,format,480U,800U);}
static inline __attribute__((always_inline)) uint32_t leo_scanout_bgra32(const uint8_t *p,uint32_t format)
{
 uint32_t r=format==0x42475241U?p[2]:p[0],g=p[1],b=format==0x42475241U?p[0]:p[2];
 return ((uint32_t)p[3]<<24)|(r<<16)|(g<<8)|b;
}
static void leo_scanout_copy_row(volatile uint32_t *out,const uint8_t *pixels,uint32_t format)
{for(unsigned int x=0;x<480;x++)out[x]=leo_scanout_bgra32(pixels+x*4,format);}
/* Device memory: full-width volatile loads/stores, no SIMD/cache changes. */
static inline void leo_scanout_copy_bgra_row(volatile uint32_t *out,const volatile uint32_t *source)
{
 for(unsigned i=0;i<480;i+=8){
  out[i]=source[i];out[i+1]=source[i+1];out[i+2]=source[i+2];out[i+3]=source[i+3];
  out[i+4]=source[i+4];out[i+5]=source[i+5];out[i+6]=source[i+6];out[i+7]=source[i+7];
 }
}
/* The two supported canvases have exact integer mappings to the same panel.
 * No floating point, source mutation or physical-geometry changes. */
static unsigned int leo_scanout_source_y(unsigned int y,unsigned int height)
{return height==480U?(y*3U)/5U:y;}
static void leo_scanout_expand_row(volatile uint32_t *out,const uint8_t *pixels,
                                  uint32_t width,uint32_t format)
{
 if(width==480U){leo_scanout_copy_row(out,pixels,format);return;}
 for(unsigned int pair=0;pair<160U;pair++){
  uint32_t a=leo_scanout_bgra32(pixels+pair*8U,format);
  uint32_t b=leo_scanout_bgra32(pixels+pair*8U+4U,format);
  out[pair*3U]=a;out[pair*3U+1U]=a;out[pair*3U+2U]=b;
 }
}
/* Out-of-line entry points allow only the pure row unit to use -O2. */
#ifdef __cplusplus
extern "C" {
#endif
void leo_scanout_fast_expand_row(volatile uint32_t *,const uint8_t *,uint32_t,uint32_t);
void leo_scanout_fast_copy_row(volatile uint32_t *,const volatile uint32_t *);
#ifdef __cplusplus
}
#endif
#endif
