/* The wheel of the power off, pure C: also compiled by wheel/test.py on the PC. 320x480 BGRA, 1280 bytes a row. */
#ifndef LEO_WHEEL_DRAW_H
#define LEO_WHEEL_DRAW_H
#include "leo_wheel_table.h"
#define LEO_WHEEL_X ((320U-LEO_WHEEL_W)/2U)
#define LEO_WHEEL_Y ((480U-LEO_WHEEL_H)/2U)
#define LEO_WHEEL_STEP_MS 83U                    /* 12 steps, one turn a second */
/* step: the brightest spoke, clockwise from the top; those it has passed fade to a quarter. The rest of the picture is not touched */
static void leo_wheel_draw(unsigned char *pixels,unsigned step)
{
 for(unsigned y=0;y<LEO_WHEEL_H;y++){
  unsigned char *to=pixels+(LEO_WHEEL_Y+y)*1280U+LEO_WHEEL_X*4U;
  for(unsigned x=0;x<LEO_WHEEL_W;x++,to+=4){
   const unsigned v=leo_wheel_table[y][x],behind=(step%LEO_WHEEL_SPOKES+LEO_WHEEL_SPOKES-(v>>8))%LEO_WHEEL_SPOKES;
   const unsigned light=(v&255U)*(255U-behind*191U/(LEO_WHEEL_SPOKES-1U))/255U;
   to[0]=to[1]=to[2]=(unsigned char)light;to[3]=255U;
  }
 }
}
#endif