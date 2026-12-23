#ifndef IOS6_LEO_BATTERY_PROPERTIES_H
#define IOS6_LEO_BATTERY_PROPERTIES_H
#include "IOS6LeoGaugeReading.h"
/* A failed/unready sample must not leave previous measurements looking current.
 * Historical success time is maintained separately by the polling service. */
template <class Registry> static void
leo_gauge_publish_measurements(Registry *registry,const LeoGaugeReading *reading)
{
 if(!reading){
  static const char *keys[]={"VoltageMillivolts","CurrentMilliamps","GaugeStatusRaw",
   "TemperatureADC","BatteryIDADC","AccumulatedCurrentRaw"};
  for(unsigned i=0;i<sizeof(keys)/sizeof(keys[0]);++i)registry->removeProperty(keys[i]);
  return;
 }
 registry->setProperty("VoltageMillivolts",reading->voltageMV,32);
 registry->setProperty("CurrentMilliamps",(unsigned long long)(int64_t)reading->currentMA,64);
 registry->setProperty("GaugeStatusRaw",reading->status,32);
 registry->setProperty("TemperatureADC",reading->temperatureADC,32);
 registry->setProperty("BatteryIDADC",reading->idADC,32);
 registry->setProperty("AccumulatedCurrentRaw",(unsigned long long)(int64_t)reading->accumulatorRaw,64);
}
#endif
