#ifndef IOS6_LEO_GAUGE_READING_H
#define IOS6_LEO_GAUGE_READING_H
#include <stdint.h>
struct LeoGaugeReading {uint32_t status,temperatureADC,idADC,voltageMV;int32_t currentMA,accumulatorRaw;};
static int32_t leo_gauge_signed(uint16_t v){return v&0x8000U?(int32_t)v-65536:(int32_t)v;}
static int leo_gauge_decode(uint8_t status,const uint8_t *raw,LeoGaugeReading *out)
{
 /* Linux pin 52a4109e13f877d4bf97cbf03d3b640fa9cd98ce:
  * drivers/power/ds2746_param.c::__ds2746_battery_adc_udpate requires
  * STATUS_AIN0 (bit 0) AND STATUS_AIN1 (bit 1) before consuming ADCs.
  * A successful I2C transaction alone does not establish a ready sample. */
 if(status==255U || (status&3U)!=3U)return 0;
 if(!raw||!out)return 0;unsigned nonFF=0;for(unsigned i=0;i<10;i++)if(raw[i]!=255U)++nonFF;
 if(!nonFF)return 0;
 uint16_t v[5];for(unsigned i=0;i<5;i++)v[i]=(uint16_t)((uint16_t)raw[2*i]<<8)|raw[2*i+1];
 out->status=status;out->temperatureADC=v[0]>>4;out->idADC=v[1]>>4;
 /* Same pin, include/linux/ds2746_param_config.h lines 262-265:
  * mV = (VADC >> 4)*244/100; mA = (signed IADC/4)*625/1580.
  * Retain Linux's integer truncation order for negative currents. */
 out->voltageMV=(v[2]>>4)*244U/100U;out->currentMA=(leo_gauge_signed(v[3])/4)*625/1580;
 /* DS2746 Rev4, Current Accumulation/Figure9: ACR is an unsigned
  * 0000..FFFF up/down counter, unlike the signed CURRENT register. The
  * pinned Linux driver's sign extension is not the hardware contract.
  * Keep it raw: the -500mAh origin/pack calibration is NOT proven. */
 out->accumulatorRaw=v[4];return 1;
}
#endif
