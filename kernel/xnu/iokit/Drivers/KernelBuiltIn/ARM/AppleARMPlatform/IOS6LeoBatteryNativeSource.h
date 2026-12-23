#ifndef IOS6_LEO_BATTERY_NATIVE_SOURCE_H
#define IOS6_LEO_BATTERY_NATIVE_SOURCE_H
#include <IOKit/pwr_mgt/IOPMPowerSource.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/IOTimerEventSource.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSBoolean.h>
#include <libkern/c++/OSCollectionIterator.h>
#include <libkern/c++/OSSerialize.h>
#include <libkern/c++/OSString.h>
#include <libkern/c++/OSSymbol.h>
#include "IOS6LeoPhotoIntegrity.h"
#include "IOS6LeoBatteryPowerSnapshot.h"
/* Included once by the hardware telemetry TU. No charger, gauge or GPIO IO.
 * Publication requires the exact locally signed SB unavailable-state guard
 * AND the complete existing vnode/page/dependency enforcement to be active. */
class IOS6LeoBatteryNativeSource : public IOPMPowerSource {
 OSDeclareDefaultStructors(IOS6LeoBatteryNativeSource)
 IOLock *snapshotLock,*updateLock;OSDictionary *publishedSnapshot;
 LeoBatteryPowerSnapshot sample;bool registered,watchAdded;
 IOWorkLoop *watchLoop;IOTimerEventSource *watch;
 static uint64_t nowNS(){uint64_t ns=0;(absolutetime_to_nanoseconds)(mach_absolute_time(),&ns);return ns;}
 static bool consumerReady(){
  static const unsigned char guardedCD[20]={0x10,0x7e,0x67,0xc0,0xe2,0xe8,0x1f,0x6d,0x5b,0x65,0x66,0x51,0x72,0xd5,0x73,0x3b,0x95,0x70,0x65,0x6c};
  return leo_photos_find_approved_image(guardedCD)&&leo_photos_integrity_ready()==1;
 }
 static bool number(OSDictionary *d,const char *key,uint64_t value,unsigned bits){
  OSNumber *n=OSNumber::withNumber(value,bits);if(!n)return false;
  bool ok=d->setObject(key,n);n->release();return ok;
 }
 static OSDictionary *dictionary(const LeoBatteryPowerSnapshot &p){
  OSDictionary *d=OSDictionary::withCapacity(24);if(!d)return 0;
  bool ok=number(d,"CurrentCapacity",p.capacity_mah,32)&&number(d,"MaxCapacity",p.max_capacity_mah,32)&&
   number(d,"Voltage",p.voltage_mv,32)&&number(d,"Amperage",(uint64_t)(int64_t)p.current_ma,64)&&
   number(d,"InstantAmperage",(uint64_t)(int64_t)p.current_ma,64)&&
   number(d,"EstimateSampleNanoseconds",p.sample_ns,64)&&number(d,"EstimateMaximumAgeNanoseconds",p.max_age_ns,64)&&
   d->setObject("BatteryInstalled",kOSBooleanTrue)&&d->setObject("CapacityEstimated",kOSBooleanTrue)&&
   d->setObject("CapacityCalibrated",kOSBooleanFalse)&&d->setObject("PackManufacturerVerified",kOSBooleanFalse)&&
   d->setObject("IsCharging",p.charging?kOSBooleanTrue:kOSBooleanFalse)&&
   d->setObject("ExternalConnected",p.external_connected?kOSBooleanTrue:kOSBooleanFalse)&&
   d->setObject("ExternalChargeCapable",p.charging?kOSBooleanTrue:kOSBooleanFalse)&&
   d->setObject("FullyCharged",kOSBooleanFalse)&&d->setObject("FullyChargedKnown",kOSBooleanFalse)&&
   d->setObject("ChargerControlImplemented",kOSBooleanFalse)&&d->setObject("TemperatureCalibrated",kOSBooleanFalse);
  OSString *model=OSString::withCString("BB81100 1230mAh; provisional software estimate");
  ok=ok&&model&&d->setObject("Model",model);if(model)model->release();
  if(!ok){d->release();return 0;}return d;
 }
 void clearNativeKeys(){
  static const char *keys[]={"CurrentCapacity","MaxCapacity","Voltage","Amperage","InstantAmperage",
   "IsCharging","ExternalConnected","ExternalChargeCapable","FullyCharged","BatteryInstalled",
   "EstimateSampleNanoseconds","EstimateMaximumAgeNanoseconds"};
  for(unsigned i=0;i<sizeof(keys)/sizeof(keys[0]);++i){properties->removeObject(keys[i]);removeProperty(keys[i]);}
 }
 static void watchdog(OSObject *owner,IOTimerEventSource *timer){
  IOS6LeoBatteryNativeSource *s=OSDynamicCast(IOS6LeoBatteryNativeSource,owner);
  if(s)s->expire();(void)timer->setTimeoutMS(1000);
 }
 void invalidateGated(uint32_t reason){
  OSDictionary *old=0;bool notify=false;
  IOLockLock(snapshotLock);notify=sample.valid!=0;old=publishedSnapshot;publishedSnapshot=0;
  sample=leo_battery_power_unknown(reason);clearNativeKeys();IOLockUnlock(snapshotLock);
  if(old)old->release();
  /* Removal is a state transition even when base updateStatus has no changed values. */
  if(registered&&notify)messageClients(kIOPMMessageBatteryStatusHasChanged);
 }
public:
 virtual bool init(void){
  snapshotLock=updateLock=0;publishedSnapshot=0;registered=watchAdded=false;watchLoop=0;watch=0;
  bzero(&sample,sizeof(sample));if(!IOPMPowerSource::init())return false;
  snapshotLock=IOLockAlloc();updateLock=IOLockAlloc();return snapshotLock&&updateLock;
 }
 virtual bool start(IOService *provider){
  if(!IOPMPowerSource::start(provider))return false;
  setName("IOS6LeoBatteryPowerSource");setProperty("ReadOnly",true);
  watchLoop=IOWorkLoop::workLoop();watch=IOTimerEventSource::timerEventSource(this,watchdog);
  if(!watchLoop||!watch||watchLoop->addEventSource(watch)!=kIOReturnSuccess)return false;
  watchAdded=true;return watch->setTimeoutMS(1000)==kIOReturnSuccess;
 }
 virtual bool serializeProperties(OSSerialize *serialize) const {
  if(!serialize||!snapshotLock||!consumerReady())return false;
  OSDictionary *d=0;LeoBatteryPowerSnapshot p;
  IOLockLock(snapshotLock);p=sample;d=publishedSnapshot;if(d)d->retain();IOLockUnlock(snapshotLock);
  if(!d)return false;
  bool ok=leo_battery_power_available(&p,nowNS())&&d->serialize(serialize);
  /* A delayed serialization cannot turn an expired snapshot into a new reading.
   * On false, the actual MIG implementation returns Unsupported, no dictionary. */
  IOLockLock(snapshotLock);bool same=publishedSnapshot==d&&sample.valid&&sample.sample_ns==p.sample_ns;IOLockUnlock(snapshotLock);
  ok=ok&&same&&leo_battery_power_available(&p,nowNS())&&consumerReady();d->release();return ok;
 }
 virtual IOReturn setProperties(OSObject *){return kIOReturnUnsupported;}
 void invalidate(uint32_t reason){
  if(!snapshotLock||!updateLock)return;
  IOLockLock(updateLock);invalidateGated(reason);IOLockUnlock(updateLock);
 }
 void expire(){
  IOLockLock(updateLock);uint64_t now=nowNS();
  IOLockLock(snapshotLock);bool stale=sample.valid&&!leo_battery_power_available(&sample,now);IOLockUnlock(snapshotLock);
  if(stale||!consumerReady())invalidateGated(LEO_POWER_STALE);
  IOLockUnlock(updateLock);
 }
 void publish(const LeoBatteryPowerSnapshot &p){
  IOLockLock(updateLock);
  if(!consumerReady()||!leo_battery_power_available(&p,nowNS())){invalidateGated(p.reason);IOLockUnlock(updateLock);return;}
  OSDictionary *d=dictionary(p);if(!d){invalidateGated(LEO_POWER_READING);IOLockUnlock(updateLock);return;}
  OSCollectionIterator *it=OSCollectionIterator::withCollection(d);
  if(!it){d->release();invalidateGated(LEO_POWER_READING);IOLockUnlock(updateLock);return;}
  IOLockLock(snapshotLock);OSDictionary *old=publishedSnapshot;
  OSObject *key;bool ok=true;
  while((key=it->getNextObject())){
   const OSSymbol *symbol=OSDynamicCast(OSSymbol,key);if(!symbol){ok=false;break;}
   OSObject *value=d->getObject(symbol);setPSProperty(symbol,value);
   if(properties->getObject(symbol)!=value){ok=false;break;}
  }
  if(ok){sample=p;publishedSnapshot=d;}else{publishedSnapshot=0;sample=leo_battery_power_unknown(LEO_POWER_READING);clearNativeKeys();}
  IOLockUnlock(snapshotLock);it->release();if(old)old->release();
  if(!ok){d->release();if(registered)messageClients(kIOPMMessageBatteryStatusHasChanged);IOLockUnlock(updateLock);return;}
  if(!registered){registered=true;registerService();}
  /* Writer lock spans the base properties iterator and notifications. Readers
   * use only snapshotLock, which is never held across callbacks. */
  IOPMPowerSource::updateStatus();IOLockUnlock(updateLock);
 }
 virtual void free(){
  if(watch)watch->cancelTimeout();if(watchAdded)watchLoop->removeEventSource(watch);
  if(watch)watch->release();if(watchLoop)watchLoop->release();
  if(publishedSnapshot)publishedSnapshot->release();if(snapshotLock)IOLockFree(snapshotLock);if(updateLock)IOLockFree(updateLock);
  /* This pinned XNU base frees its own members but omits super::free().
   * Complete the local chain once; do not leak failed init/attach/start. */
  IOPMPowerSource::free();IOService::free();
 }
};
OSDefineMetaClassAndStructors(IOS6LeoBatteryNativeSource,IOPMPowerSource)
#endif
