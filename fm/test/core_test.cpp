// PC test of the part of IOS6LeoFM.h between the FM CORE marks (run.py cuts it out into core.inc).
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include "core.inc"
static int bad;
#define CHECK(x) do{if(!(x)){bad++;printf("FAILED line %d: %s\n",__LINE__,#x);}}while(0)
static void group(FmRds *r,uint16_t a,uint16_t b,uint16_t c,uint16_t d,int spoil=-1){
 uint8_t t[15]={0};const uint16_t w[4]={a,b,c,d};
 for(int i=0;i<4;i++){t[3*i]=(uint8_t)(i<<4|(spoil==i?0x0c:0x04));t[3*i+1]=(uint8_t)(w[i]>>8);t[3*i+2]=(uint8_t)w[i];}
 t[12]=0x7c;t[13]=t[14]=0xff;fm_rds_fifo(r,t,15);
}
static void name(FmRds *r,const char *s,int spoil=-1){for(int i=0;i<4;i++)group(r,0xd3c2,(uint16_t)(0x0408|i),0xe0cd,(uint16_t)(s[2*i]<<8|(uint8_t)s[2*i+1]),i==1?spoil:-1);}
int main(void){
 uint8_t p[16];const uint8_t f[2]={0x9c,0x92};
 CHECK(fm_packet(p,0x0a,false,f,2)==8&&!memcmp(p,"\x01\x15\xfc\x04\x0a\x00\x9c\x92",8));
 const uint8_t one=2;CHECK(fm_packet(p,0x12,true,&one,1)==7&&!memcmp(p,"\x01\x15\xfc\x03\x12\x01\x02",7));
 const uint8_t answer[]={4,0x0e,8,1,0x15,0xfc,0,0x12,1,1,0},other[]={4,0x0e,4,1,3,0x0c,0},irq[]={4,0xff,1,8},vendor[]={4,0xff,2,2,0};
 CHECK(fm_kind(answer,sizeof(answer))==1);CHECK(!fm_kind(other,sizeof(other)));CHECK(fm_kind(irq,4)==2);CHECK(!fm_kind(vendor,5));CHECK(!fm_kind(answer,4));
 CHECK(fm_in_band(101549)==101500&&fm_in_band(101550)==101600&&fm_in_band(1)==87500&&fm_in_band(200000)==108000);
 CHECK(fm_next(108000,true)==87500&&fm_next(87500,false)==108000&&fm_next(100000,true)==100100&&fm_next(100000,false)==99900);
 FmRds r;fm_rds_clear(&r);
 name(&r,"RADIO  1");CHECK(!memcmp(r.ps,"        ",8));                 // once is not enough
 name(&r,"RADIO  1");CHECK(!memcmp(r.ps,"RADIO  1",8));CHECK(r.pi==0xd3c2);
 r.changed=false;name(&r,"RADIO  1");CHECK(!r.changed);
 name(&r,"XXYYZZQQ",3);CHECK(!memcmp(r.ps,"RADIO  1",8));CHECK(r.bad==1);
 name(&r,"RADIO  1",1);CHECK(!memcmp(r.ps,"RADIO  1",8));               // B broken: its D must not be used
 const char *text="Now: a song by somebody\r";const int n=(int)strlen(text);
 for(int i=0;i*4<n;i++){char t[4]={' ',' ',' ',' '};for(int k=0;k<4&&i*4+k<n;k++)t[k]=text[i*4+k];group(&r,0xd3c2,(uint16_t)(0x2400|i),(uint16_t)(t[0]<<8|t[1]),(uint16_t)(t[2]<<8|t[3]));}
 CHECK(r.rtLen==23&&!memcmp(r.rt,text,23));
 group(&r,0xd3c2,0x2410,0x4142,0x4344);CHECK(r.rtLen==4&&!memcmp(r.rt,"ABCD    ",8));   // a new text empties the old one
 const uint8_t cut[4]={0x10,4,8,0x30};fm_rds_fifo(&r,cut,4);CHECK(fm_rds_fifo(&r,cut,2)==0);
 uint32_t x=1;uint8_t noise[240];for(int k=0;k<20000;k++){for(unsigned i=0;i<240;i++){x=x*1664525u+1013904223u;noise[i]=(uint8_t)(x>>24);}fm_rds_fifo(&r,noise,240);CHECK(r.rtLen<=64);}
 printf(bad?"%d FAILED\n":"core: all passed\n",bad);return bad!=0;
}
