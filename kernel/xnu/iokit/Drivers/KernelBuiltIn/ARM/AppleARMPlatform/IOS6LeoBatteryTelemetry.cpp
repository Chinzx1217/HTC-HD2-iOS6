#if defined(BOARD_CONFIG_QSD8250_LEO)
#include <IOKit/IOService.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/IOTimerEventSource.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <libkern/c++/OSNumber.h>
#include "IOS6LeoBatteryProperties.h"
#include "IOS6LeoBatteryCapture.h"
#include "IOS6LeoBatteryObservation.h"
#include "IOS6LeoAlerts.h"
#include <machine/machine_routines.h>
extern "C" {
#include <mach/mach_time.h>
int ios6leo_hardware_gauge(uint8_t *,uint8_t *);
}
#include "IOS6LeoBatteryNativeSource.h"
/* RUN40 raw capture wrappers begin */
/* Static zero initialization is once per boot. Never reopen a consumed budget.
 * HD2 is UP: IRQ masking serializes fixed RAM copies only, preserving entry
 * state. Formatting, registry allocation, gauge reads and SD IO stay outside. */
static LeoBatteryCaptureQueue batteryCapture;
static void ios6leo_battery_capture_publish(const LeoBatteryCaptureSample *sample)
{
 boolean_t enabled=ml_set_interrupts_enabled(FALSE);
 (void)leo_battery_capture_publish(&batteryCapture,sample);
 OSMemoryBarrier();ml_set_interrupts_enabled(enabled);
}
extern "C" uint32_t ios6leo_battery_capture_peek(LeoBatteryCaptureRecord *record)
{
 boolean_t enabled=ml_set_interrupts_enabled(FALSE);
 uint32_t pending=leo_battery_capture_peek(&batteryCapture,record);
 OSMemoryBarrier();ml_set_interrupts_enabled(enabled);return pending;
}
extern "C" uint32_t ios6leo_battery_capture_commit(uint32_t sequence)
{
 boolean_t enabled=ml_set_interrupts_enabled(FALSE);
 uint32_t committed=leo_battery_capture_commit(&batteryCapture,sequence);
 OSMemoryBarrier();ml_set_interrupts_enabled(enabled);return committed;
}
/* RUN40 raw capture wrappers end */
/* Raw producer remains separate from the gated native IOPMPowerSource.
 * No charger/calibration writes; missing or stale native samples become unknown.
 * Cable word: pinned MSM_SHARED_RAM_PHYS0x00100000 + htc_battery0xEF20C.
 * It provides presence only; USB versus AC requires the real USB classifier. */
class IOS6LeoBatteryTelemetry : public IOService {
 OSDeclareDefaultStructors(IOS6LeoBatteryTelemetry)
 IOWorkLoop *loop;IOTimerEventSource *timer;
 IOMemoryDescriptor *smem;IOMemoryMap *map;uint32_t ticks,cable,notes;
 LeoBatteryObservation estimate;bool estimateVisible;
 IOS6LeoBatteryNativeSource *nativeSource;
 void publishEstimate(const LeoBatteryEstimate &e,uint64_t ns){
  estimateVisible=e.valid!=0;setProperty("CapacityEstimateValid",estimateVisible);
  setProperty("CapacityEstimateReason",e.reason,32);
  if(!e.valid){
   removeProperty("EstimatedPercentHundredths");removeProperty("EstimatedCapacityMilliampHours");
   removeProperty("EstimatedTemperatureTenthsC");removeProperty("EstimateSampleNanoseconds");
   removeProperty("ChargingObserved");removeProperty("ChargingObservationKnown");return;
  }
  setProperty("EstimatedPercentHundredths",e.percent_001,32);
  setProperty("EstimatedCapacityMilliampHours",e.capacity_mah,32);
  setProperty("EstimatedTemperatureTenthsC",(unsigned long long)(int64_t)e.temperature_model_01c,64);
  setProperty("EstimateSampleNanoseconds",ns,64);
  setProperty("ChargingObservationKnown",e.charging_known!=0);
  if(e.charging_known)setProperty("ChargingObserved",e.charging_observed!=0);
  else removeProperty("ChargingObserved");
 }

 static void tick(OSObject *o,IOTimerEventSource *t){
  IOS6LeoBatteryTelemetry *s=OSDynamicCast(IOS6LeoBatteryTelemetry,o);if(s)s->poll();
  (void)t->setTimeoutMS(1000);
 }
 void poll(){
  uint64_t ns=0;(absolutetime_to_nanoseconds)(mach_absolute_time(),&ns);
  /* Observation sessions discard discontinuous ACR history and require three
   * coherent fresh polls before a new explicitly provisional KADC anchor. */
  LeoBatteryEstimate currentEstimate=leo_battery_observation_view(&estimate,ns);
  if(estimateVisible&&!currentEstimate.valid)publishEstimate(currentEstimate,ns);
  uint32_t rawCable=0;bool cableKnown=map&&map->getAddress();
  if(cableKnown){OSMemoryBarrier();rawCable=*(volatile uint32_t *)(map->getAddress()+0x20cU);OSMemoryBarrier();}
  ios6leo_alerts_tick(cableKnown,rawCable);
  bool changed=cableKnown&&rawCable!=cable;
  if(!changed&&ticks++%30U)return;if(cableKnown)cable=rawCable;
  uint8_t status=0,raw[10];int result=ios6leo_hardware_gauge(&status,raw);LeoGaugeReading reading={};
  bool valid=!result&&leo_gauge_decode(status,raw,&reading);
  /* Timestamp the completed bounded read, not the start of a delayed poll. */
  (absolutetime_to_nanoseconds)(mach_absolute_time(),&ns);
  ios6leo_alerts_gauge(valid,reading.voltageMV,reading.currentMA);
  LeoBatteryCaptureSample capture={};capture.ns=ns;capture.result=result;
  capture.valid=valid;capture.status=status;capture.voltage_mv=reading.voltageMV;
  capture.current_ma=reading.currentMA;capture.temp_adc=reading.temperatureADC;
  capture.id_adc=reading.idADC;capture.acr_raw=(uint32_t)reading.accumulatorRaw;
  capture.cable_known=cableKnown;capture.cable_raw=rawCable;
  ios6leo_battery_capture_publish(&capture);
  LeoBatterySample sample={};sample.ns=ns;sample.result=result;sample.valid=valid;
  sample.status=status;sample.voltage_mv=reading.voltageMV;sample.current_ma=reading.currentMA;
  sample.temp_adc=reading.temperatureADC;sample.id_adc=reading.idADC;
  sample.acr_raw=reading.accumulatorRaw;sample.cable_known=cableKnown;sample.cable_raw=rawCable;
  sample.identity_epoch=1;currentEstimate=leo_battery_observation_feed(&estimate,&sample,ns);
  publishEstimate(currentEstimate,ns);
  if(nativeSource)nativeSource->publish(leo_battery_power_snapshot(&currentEstimate,&sample,ns,estimate.max_age_ns));
  setProperty("ObservationEpoch",estimate.epoch,64);
  setProperty("ReadingValid",valid);setProperty("LastAttemptNanoseconds",ns,64);
  setProperty("LastTransportResult",(unsigned long long)(int64_t)result,64);
  setProperty("GaugeReadSucceeded",!result);
  setProperty("GaugeADCReady",!result&&status!=255U&&(status&3U)==3U);
  if(!result)setProperty("LastStatusRaw",status,32);else removeProperty("LastStatusRaw");
  setProperty("CablePresenceKnown",cableKnown);if(cableKnown)setProperty("CablePresenceRaw",rawCable,32);
  leo_gauge_publish_measurements(this,valid?&reading:0);
  if(valid){
   setProperty("LastSuccessNanoseconds",ns,64);
  }
  if(notes<96U){++notes;IOLog("IOS6LEO BATTERY readonly ns=%llu result=%d valid=%u status=%02x voltage-mV=%u current-mA=%d temp-adc=%u id-adc=%u acr-raw=%u cable-known=%u cable-raw=%x SOC=unknown temperature-C=unknown charger-outputs-unchanged\n",
   ns,result,(unsigned)valid,(unsigned)status,reading.voltageMV,reading.currentMA,reading.temperatureADC,reading.idADC,reading.accumulatorRaw,(unsigned)cableKnown,rawCable);}
 }
public:
 virtual bool init(OSDictionary *d=0){loop=0;timer=0;smem=0;map=0;ticks=notes=0;cable=0xffffffffU;estimateVisible=false;nativeSource=0;leo_battery_observation_reset(&estimate,LEO_BATTERY_PACK_BB81100_1230,60000000000ULL,120000000000ULL);return IOService::init(d);}
 virtual bool start(IOService *provider){
  if(!IOService::start(provider))return false;
  smem=IOMemoryDescriptor::withPhysicalAddress(0x001ef000U,4096,kIODirectionIn);map=smem?smem->map(kIOMapInhibitCache):0;
  loop=IOWorkLoop::workLoop();timer=IOTimerEventSource::timerEventSource(this,tick);
  if(!loop||!timer||loop->addEventSource(timer)!=kIOReturnSuccess)return false;
  setName("IOS6LeoBatteryReadOnly");setProperty("ReadOnly",true);setProperty("CapacityCalibrated",false);
  setProperty("TemperatureCalibrated",false);setProperty("ChargerControlImplemented",false);
  setProperty("CapacityEstimateModel","BB81100-1230 software KADC anchor plus relative ACR");
  setProperty("CapacityEstimated",true);setProperty("NominalCapacityMilliampHours",LEO_STOCK_CAPACITY_MAH,32);
  setProperty("PackLabelFromUser","BB81100 1230mAh");setProperty("PackManufacturerVerified",false);
  setProperty("CapacityUnavailableReason","No calibrated SOC; provisional readonly estimate only");
  setProperty("TemperatureUnavailableReason","Pack thermistor mapping unverified");
  nativeSource=new IOS6LeoBatteryNativeSource;
  if(nativeSource){
   bool attached=nativeSource->init()&&nativeSource->attach(this);
   if(!attached||!nativeSource->start(this)){if(attached)nativeSource->detach(this);nativeSource->release();nativeSource=0;}
  }
  return timer->setTimeoutMS(1000)==kIOReturnSuccess;
 }
 virtual void free(){
  if(timer)timer->cancelTimeout();if(loop&&timer)loop->removeEventSource(timer);
  if(nativeSource){nativeSource->detach(this);nativeSource->release();}
  if(timer)timer->release();if(loop)loop->release();if(map)map->release();if(smem)smem->release();IOService::free();
 }
};
OSDefineMetaClassAndStructors(IOS6LeoBatteryTelemetry,IOService)
void ios6leo_register_battery_telemetry(IOService *platform){
 IOS6LeoBatteryTelemetry *s=new IOS6LeoBatteryTelemetry;if(!s)return;
 bool attached=s->init()&&s->attach(platform);
 if(attached&&s->start(platform)){s->registerService();IOLog("IOS6LEO BATTERY read-only telemetry published; native estimate gated; charger outputs unchanged\n");}
 else if(attached)s->detach(platform);s->release();
}
#endif
