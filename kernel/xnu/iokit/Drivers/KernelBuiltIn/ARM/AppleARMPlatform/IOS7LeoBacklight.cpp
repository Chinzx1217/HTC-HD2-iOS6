#if defined(BOARD_CONFIG_QSD8250_LEO)
/* HTC Leo backlight: stock iOS brightness requests drive the real microP
 * protocol through the serialized touch-owned I2C0 bus. Hardware errors are
 * returned and the requested level is not reported as successfully applied. */
#include <IOKit/IOService.h>
#include <IOKit/IOLib.h>
#include <IOKit/IOPlatformExpert.h>
#include <libkern/c++/OSDictionary.h>
#include <libkern/c++/OSCollectionIterator.h>
#include <libkern/c++/OSNumber.h>
#include <libkern/c++/OSString.h>
#include <libkern/c++/OSBoolean.h>
#include <libkern/c++/OSData.h>
#include "IOS6LeoPowerObservation.h"
#include "IOS6LeoPowerButton.h"

extern "C" int ios6leo_hardware_backlight(uint32_t level);

class IOS7LeoBacklight : public IOService {
    OSDeclareDefaultStructors(IOS7LeoBacklight)
    unsigned notes;
    LeoPowerObservation powerObservation;
    IOLock *hardwareLock;
    uint32_t appliedLevel,requestedLevel;bool appliedKnown,requestedKnown,displayOn;
    bool physicalPressed,physicalPressOn,physicalBlank;uint64_t physicalPressNs;unsigned physicalRetries,blankTicks;
    /* RUN34 (Claude): a failed nonzero level (e.g. the boot request before the
     * microP bus owner is ready) is retried from the button tick instead of
     * leaving the loader brightness until the next wake. */
    unsigned levelRetries,levelRetryTicks;
public:
    virtual bool init(OSDictionary *properties = 0);
    virtual IOReturn setProperties(OSObject *properties);
    IOReturn setDisplayPower(uint32_t state);
    void observe(LeoPowerObservation *out);
    int dark(void) const {return appliedKnown && appliedLevel==0;}
    void physicalPowerKey(uint32_t down,uint64_t now);
    void retryPhysicalBlank();
    virtual void free(void);
    virtual IOReturn newUserClient(task_t owningTask, void *securityID, UInt32 type,
                                   OSDictionary *properties, IOUserClient **handler);
};
OSDefineMetaClassAndStructors(IOS7LeoBacklight, IOService)

bool IOS7LeoBacklight::init(OSDictionary *properties)
{
    bzero(&powerObservation,sizeof(powerObservation));
    notes = 0;appliedLevel=requestedLevel=0;appliedKnown=requestedKnown=false;displayOn=true;hardwareLock=IOLockAlloc();
    physicalPressed=physicalPressOn=physicalBlank=false;physicalPressNs=0;physicalRetries=0;
    levelRetries=levelRetryTicks=blankTicks=0;
    return hardwareLock && IOService::init(properties);
}

void IOS7LeoBacklight::free(void)
{if(hardwareLock)IOLockFree(hardwareLock);IOService::free();}

IOReturn IOS7LeoBacklight::setProperties(OSObject *properties)
{
    OSDictionary *dict = OSDynamicCast(OSDictionary, properties);
    if (!dict)
        return kIOReturnBadArgument;
    OSObject *levelObject=dict->getObject("backlight-level");
    OSObject *brightnessObject=dict->getObject("brightness");
    OSNumber *levelAlias=OSDynamicCast(OSNumber,levelObject);
    OSNumber *brightnessAlias=OSDynamicCast(OSNumber,brightnessObject);
    if((levelObject && (!levelAlias || levelAlias->unsigned64BitValue()>1024ULL)) ||
       (brightnessObject && (!brightnessAlias || brightnessAlias->unsigned64BitValue()>1024ULL)) ||
       (levelAlias && brightnessAlias && levelAlias->unsigned64BitValue()!=brightnessAlias->unsigned64BitValue()))
        return kIOReturnBadArgument;
    OSObject *requested=levelObject?levelObject:brightnessObject;
    if(requested){
        OSNumber *level=OSDynamicCast(OSNumber,requested);
        if(!level || level->unsigned64BitValue()>1024ULL)return kIOReturnBadArgument;
        uint32_t requestedValue=(uint32_t)level->unsigned64BitValue();
        IOLockLock(hardwareLock);
        ++powerObservation.brightness_requests;
        /* Intent remains true even when the physical transaction fails. */
        requestedLevel=requestedValue;requestedKnown=true;
        if(!requestedValue)physicalBlank=false; /* native off acknowledgement */
        uint32_t value=displayOn&&!physicalBlank?requestedValue:0;
        if(value)physicalRetries=0;
        /* A stale nonzero native request must neither perform off I/O nor
         * restart the finite key-blank retry budget. Only the tick owns it. */
        if(!physicalBlank && (!appliedKnown || appliedLevel!=value)){
            ++powerObservation.hardware_attempts;powerObservation.last_hardware_level=value;
            int result=ios6leo_hardware_backlight(value);
            powerObservation.last_hardware_result=result;if(result)++powerObservation.hardware_errors;
            if(result){appliedKnown=false;if(!value)physicalRetries=2;else{levelRetries=LEO_LEVEL_RETRIES;levelRetryTicks=0;}IOLockUnlock(hardwareLock);IOLog("IOS6LEO BACKLIGHT hardware-error=%d requested=%u\n",result,value);return kIOReturnIOError;}
            appliedLevel=value;appliedKnown=true;levelRetries=0;
            IOLog("IOS6LEO BACKLIGHT applied level=%u microP enable=%u\n",value,value?1U:0U);
        }
        if(!value && appliedKnown && appliedLevel==0)physicalRetries=0;
        IOLockUnlock(hardwareLock);
    }
    OSCollectionIterator *keys = OSCollectionIterator::withCollection(dict);
    if (!keys)
        return kIOReturnNoMemory;
    while (OSSymbol *key = OSDynamicCast(OSSymbol, keys->getNextObject())) {
        OSObject *value = dict->getObject(key);
        OSNumber *number = OSDynamicCast(OSNumber, value);
        if (notes < 32) {
            notes++;
            IOLog("Leo backlight set %s type=%s value=%llu\n", key->getCStringNoCopy(),
                  value ? value->getMetaClass()->getClassName() : "-",
                  number ? (unsigned long long)number->unsigned64BitValue() : 0ULL);
        }
        /* Keep the last requested value visible in the registry. */
        if (value)
            setProperty(key, value);
    }
    keys->release();
    return kIOReturnSuccess;
}

/* Native iOS6 RequestPowerChange: initial state1 enables display; state0
 * disables it. Keep desired brightness separate from the applied off level. */
IOReturn IOS7LeoBacklight::setDisplayPower(uint32_t state)
{
    IOLockLock(hardwareLock);
    powerObservation.last_power_state=state;
    if(state>1U){++powerObservation.power_invalid;IOLockUnlock(hardwareLock);return kIOReturnBadArgument;}
    if(state)++powerObservation.power1_requests;else ++powerObservation.power0_requests;
    displayOn=state!=0;physicalBlank=false;
    if(state)physicalRetries=0; /* explicit native wake supersedes key blank */
    if(state && !requestedKnown){++powerObservation.power_not_ready;IOLockUnlock(hardwareLock);return kIOReturnNotReady;}
    uint32_t value=state?requestedLevel:0;
    if(!appliedKnown || appliedLevel!=value){
        ++powerObservation.hardware_attempts;powerObservation.last_hardware_level=value;
        int result=ios6leo_hardware_backlight(value);
        powerObservation.last_hardware_result=result;if(result)++powerObservation.hardware_errors;
        if(result){appliedKnown=false;if(!value)physicalRetries=2;else{levelRetries=LEO_LEVEL_RETRIES;levelRetryTicks=0;}IOLockUnlock(hardwareLock);return kIOReturnIOError;}
        appliedLevel=value;appliedKnown=true;levelRetries=0;
    }
    ++powerObservation.power_success;
    if(!value)physicalRetries=0;
    setProperty("DisplayPowerState",state,32);
    IOLockUnlock(hardwareLock);
    IOLog("IOS6LEO DISPLAY applied native-power=%u backlight-level=%u real-microP\n",state,value);
    return kIOReturnSuccess;
}

IOReturn IOS7LeoBacklight::newUserClient(task_t owningTask, void *securityID, UInt32 type,
                                         OSDictionary *properties, IOUserClient **handler)
{
    if (notes < 32) {
        notes++;
        IOLog("Leo backlight user client requested type=%u (unsupported)\n", (unsigned)type);
    }
    return kIOReturnUnsupported;
}

/* Runs outside the GPIO lock, with the same hardwareLock -> touch-I2C
 * lock order used by native brightness. The original HID down/up still goes
 * to backboardd; this only removes the backlight delay on a short release. */
void IOS7LeoBacklight::physicalPowerKey(uint32_t down,uint64_t now)
{
    if(down>1U || !now)return;
    IOLockLock(hardwareLock);
    if(down){
        if(!physicalPressed){physicalPressed=true;physicalPressNs=now;
            physicalPressOn=displayOn&&!physicalBlank&&requestedKnown&&requestedLevel!=0;}
        IOLockUnlock(hardwareLock);return;
    }
    bool shortRelease=physicalPressed&&physicalPressOn&&now>physicalPressNs&&now-physicalPressNs<LEO_POWER_SHORT_NS;
    physicalPressed=physicalPressOn=false;
    if(!shortRelease){IOLockUnlock(hardwareLock);return;}
    /* Native off may already have arrived between the two physical edges. */
    physicalBlank=displayOn&&requestedKnown&&requestedLevel!=0;
    if(!appliedKnown || appliedLevel!=0){
        ++powerObservation.hardware_attempts;powerObservation.last_hardware_level=0;
        int result=ios6leo_hardware_backlight(0);
        powerObservation.last_hardware_result=result;
        if(result){++powerObservation.hardware_errors;appliedKnown=false;physicalRetries=2;}
        else{appliedLevel=0;appliedKnown=true;physicalRetries=0;}
    }
    IOLockUnlock(hardwareLock);
}
void IOS7LeoBacklight::retryPhysicalBlank()
{
    if(!IOLockTryLock(hardwareLock))return;
    if(physicalRetries){
        if(physicalBlank || !displayOn || (requestedKnown&&!requestedLevel)){
            --physicalRetries;
            ++powerObservation.hardware_attempts;powerObservation.last_hardware_level=0;
            int result=ios6leo_hardware_backlight(0);
            powerObservation.last_hardware_result=result;
            if(result){++powerObservation.hardware_errors;appliedKnown=false;}
            else{appliedLevel=0;appliedKnown=true;physicalRetries=0;}
        }else physicalRetries=0;
    }
    /* The key blanked the panel but iOS never turned the display off: after 5 s
     * iOS wins, otherwise every later request to light the screen is ignored. */
    if(physicalBlank && displayOn && requestedKnown && requestedLevel){
        if(++blankTicks>=250U){blankTicks=0;physicalBlank=false;physicalRetries=0;appliedKnown=false;}
    }else blankTicks=0;
    if(displayOn && !physicalBlank && requestedKnown && requestedLevel &&
       (!appliedKnown || appliedLevel!=requestedLevel) && !levelRetries)
        levelRetries=1U; /* never give up on a screen that should be lit */
    if(levelRetries){
        /* Only while the native intent is still a lit panel not yet applied. */
        if(displayOn && !physicalBlank && requestedKnown && requestedLevel &&
           (!appliedKnown || appliedLevel!=requestedLevel)){
            if(++levelRetryTicks>=LEO_LEVEL_RETRY_TICKS){
                levelRetryTicks=0;--levelRetries;
                ++powerObservation.hardware_attempts;powerObservation.last_hardware_level=requestedLevel;
                int result=ios6leo_hardware_backlight(requestedLevel);
                powerObservation.last_hardware_result=result;
                if(result){++powerObservation.hardware_errors;appliedKnown=false;}
                else{appliedLevel=requestedLevel;appliedKnown=true;levelRetries=0;}
            }
        }else{levelRetries=0;levelRetryTicks=0;}
    }
    IOLockUnlock(hardwareLock);
}

void IOS7LeoBacklight::observe(LeoPowerObservation *out)
{
    if(!out || out->version!=1U)return;
    if(!IOLockTryLock(hardwareLock)){out->available=2;return;}
    *out=powerObservation;out->version=1;out->available=1;
    out->requested_level=requestedLevel;out->applied_level=appliedLevel;
    out->state_flags=(requestedKnown?1U:0U)|(appliedKnown?2U:0U)|(displayOn?4U:0U)|(physicalBlank?8U:0U);
    IOLockUnlock(hardwareLock);
}

/* Built-in controller retained for the boot lifetime, as the touch bus owner. */
static IOS7LeoBacklight *leoBacklightController;
extern "C" void ios6leo_backlight_observe(LeoPowerObservation *out)
{
    if(!out || out->version!=1U)return;
    out->available=0;
    if(leoBacklightController)leoBacklightController->observe(out);
}
/* 1 = the screen is really off. Lock-free hint for the pollers (Wi-Fi, touch). */
extern "C" int ios6leo_display_is_dark(void)
{return leoBacklightController?leoBacklightController->dark():0;}
extern "C" IOReturn ios6leo_display_power(uint32_t state)
{return leoBacklightController?leoBacklightController->setDisplayPower(state):kIOReturnNotReady;}

extern "C" void ios6leo_physical_power_key(uint32_t down,uint64_t now_ns)
{if(leoBacklightController)leoBacklightController->physicalPowerKey(down,now_ns);}
extern "C" void ios6leo_physical_power_tick(void)
{if(leoBacklightController)leoBacklightController->retryPhysicalBlank();}

extern "C" void ios6leo_register_backlight(IOService *display)
{
    if (!display)
        return;
    IOS7LeoBacklight *backlight = new IOS7LeoBacklight;
    if (!backlight || !backlight->init()) {
        if (backlight) backlight->release();
        IOLog("Leo backlight registration failed\n");
        return;
    }
    backlight->setName("backlight");
    backlight->setProperty("backlight-control", kOSBooleanTrue);
    /* IOGraphics-style parameter table read by backboardd (boot 2026-10-11:
     * IODisplayParameters NotFound): brightness {min, max, value}. */
    {
        OSDictionary *params = OSDictionary::withCapacity(1);
        OSDictionary *brightness = OSDictionary::withCapacity(3);
        OSNumber *min = OSNumber::withNumber(0ULL, 32);
        OSNumber *max = OSNumber::withNumber(1024ULL, 32);
        OSNumber *value = OSNumber::withNumber(1024ULL, 32);
        if (params && brightness && min && max && value) {
            brightness->setObject("min", min);
            brightness->setObject("max", max);
            brightness->setObject("value", value);
            params->setObject("brightness", brightness);
            backlight->setProperty("IODisplayParameters", params);
        }
        if (value) value->release();
        if (max) max->release();
        if (min) min->release();
        if (brightness) brightness->release();
        if (params) params->release();
    }
    /* Which device-tree root properties reach IOPlatformExpertDevice
     * (backboardd found no region-info there although the ADT has it). */
    {
        IOPlatformExpert *platform = IOService::getPlatform();
        IORegistryEntry *root = platform ? platform->getProvider() : 0;
        OSDictionary *props = root ? root->dictionaryWithProperties() : 0;
        OSCollectionIterator *it = props ? OSCollectionIterator::withCollection(props) : 0;
        if (it) {
            char line[200];
            unsigned used = 0;
            line[0] = 0;
            while (OSSymbol *key = OSDynamicCast(OSSymbol, it->getNextObject())) {
                OSData *data = OSDynamicCast(OSData, props->getObject(key));
                int n = snprintf(line + used, sizeof(line) - used, "%s%s:%u", used ? " " : "",
                                 key->getCStringNoCopy(), data ? data->getLength() : 0U);
                if (n <= 0 || (unsigned)n >= sizeof(line) - used) {
                    IOLog("Leo root properties: %s\n", line);
                    used = 0;
                    line[0] = 0;
                    n = snprintf(line, sizeof(line), "%s:%u", key->getCStringNoCopy(), data ? data->getLength() : 0U);
                    if (n <= 0 || (unsigned)n >= sizeof(line)) { line[0] = 0; continue; }
                }
                used += (unsigned)n;
            }
            if (used) IOLog("Leo root properties: %s\n", line);
            it->release();
        }
        if (props) props->release();
    }
    bool attached = backlight->attach(display);
    if (!attached || !backlight->start(display)) {
        if (attached) backlight->detach(display);
        backlight->release();
        IOLog("Leo backlight registration failed\n");
        return;
    }
    backlight->registerService();
    if(!leoBacklightController){backlight->retain();leoBacklightController=backlight;OSMemoryBarrier();}
    IOLog("Leo backlight service published (backlight-control, serialized real microP)\n");
    backlight->release();
}
#endif
