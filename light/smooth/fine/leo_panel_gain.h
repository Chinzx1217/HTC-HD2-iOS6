/* Part of pe_qsd8250_leo.c. The colour matrix of the panel's DMA as a gain. Only asked for by the serial command `fine`.
 * Offsets: Qualcomm's msm driver, its list of DMA_P registers for display revisions 3.x (0x93400.. matrix, 0x93500 / 0x93580 bias,
 * 0x93600 / 0x93680 limits, bit 3 of 0x90070 = matrix on), 1.0 = 0x200 as in its YUV table.
 * INFERRED for this phone: HTC's kernels for it only name 0x90070 and never use the matrix. So: off unless told, read back, put back.
 * It touches neither the picture's address nor the start of a picture, so "Faster Picture" does not notice it. */
#define LEO_GAIN_WORDS 28U
#define LEO_GAIN_ONE 0x200U
static uint32_t leo_gain_saved[LEO_GAIN_WORDS],leo_gain_active;
static uint32_t leo_gain_offset(unsigned i)
{
 return i==0?0x90070U:i<10U?0x93400U+(i-1U)*4U:i<13U?0x93500U+(i-10U)*4U:i<16U?0x93580U+(i-13U)*4U:
        i<22U?0x93600U+(i-16U)*4U:0x93680U+(i-22U)*4U;
}
static uint32_t leo_gain_value(unsigned i,uint32_t gain)
{
 if(i==0)return 8U;
 if(i<10U)return (i-1U)%4U?0U:gain;                                    /* the diagonal */
 return i<16U?0U:(i-16U)%2U?0xffU:0U;                                  /* no bias, limits 0..255 */
}
/* interrupts masked. The matrix goes off first, then the words get their old values. */
static void leo_gain_restore(void)
{
 leo_write(0x90070,leo_gain_saved[0]);leo_sync();
 for(unsigned i=1;i<LEO_GAIN_WORDS;i++)leo_write(leo_gain_offset(i),leo_gain_saved[i]);
 leo_sync();leo_gain_active=0;
}
/* percent <0 only read, 0 off, 50..100 gain. out: the registers now. 0 good; -1 no panel, -2 the number, -3 somebody uses it, -4 a word did not stay */
int ios6leo_panel_gain(int percent,uint32_t out[28])
{
 int r=0;
 if(percent>100||(percent>0&&percent<50))return -2;
 boolean_t e=ml_set_interrupts_enabled(FALSE);
 if(leo_mdp&&percent==0){if(leo_gain_active)leo_gain_restore();}        /* off always works */
 else if(!leo_mdp||leo_fatal_active||leo_graphics_faulted||!leo_graphics_owner)r=-1;
 else if(percent>0){
  const uint32_t gain=(LEO_GAIN_ONE*(uint32_t)percent+50U)/100U;
  if(!leo_gain_active){
   for(unsigned i=0;i<LEO_GAIN_WORDS;i++)leo_gain_saved[i]=leo_read(leo_gain_offset(i));
   if(leo_gain_saved[0])r=-3;
   else leo_gain_active=1;
  }
  for(unsigned i=1;!r&&i<LEO_GAIN_WORDS;i++)leo_write(leo_gain_offset(i),leo_gain_value(i,gain));
  leo_sync();
  for(unsigned i=1;!r&&i<LEO_GAIN_WORDS;i++)if(leo_read(leo_gain_offset(i))!=leo_gain_value(i,gain))r=-4;
  if(!r){leo_write(0x90070,leo_gain_value(0,gain));leo_sync();if(leo_read(0x90070)!=leo_gain_value(0,gain))r=-4;}
  if(r==-4)leo_gain_restore();
 }
 if(r!=-1&&out)for(unsigned i=0;i<LEO_GAIN_WORDS;i++)out[i]=leo_read(leo_gain_offset(i));
 ml_set_interrupts_enabled(e);return r;
}
