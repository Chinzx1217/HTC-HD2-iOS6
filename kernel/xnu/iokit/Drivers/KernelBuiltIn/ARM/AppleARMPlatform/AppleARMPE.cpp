//
#include "IOS6LeoWiFiDiagnostic.h"
//  AppleARMPE.cpp
//  AppleARMPlatform
//
//  Created by rms on 5/21/13.
//  Copyright (c) 2013 rms. All rights reserved.
//

#include "AppleARMPE.h"
#if defined(BOARD_CONFIG_QSD8250_LEO)
#include "IOS6LeoAboutModel.h"
#endif
#include <kern/debug.h>
#include <pexpert/device_tree.h>

#define HIGH_SCORE  100000
#define super IOPlatformExpert

OSDefineMetaClassAndStructors(AppleARMPE, IODTPlatformExpert);

bool AppleARMPE::init(OSDictionary * propTable)
{
    if (!super::init(propTable)) {
        panic("IOPlatformExpert failed to initialize");
    }
    return true;
}

extern const IORegistryPlane *gIODTPlane;
#if defined(BOARD_CONFIG_QSD8250_LEO)
extern void ios7leo_register_sd(IOService *platform);
extern void ios7leo_register_display(IOService *platform);
extern void ios7leo_prepare_root_file();
extern void ios6leo_prepare_wifi_controller();
extern void ios7leo_register_hid_touch(IOService *platform);
extern void ios6leo_register_battery_telemetry(IOService *platform);
extern "C" int ios6leo_publish_plain_key_state(void);
extern "C" void ios7leo_prepare_log_reader(void);
extern "C" int ios6leo_photos_integrity_start(IOService *);
extern void ios6leo_register_usb_serial(IOService *platform);
extern "C" void ios6leo_register_bluetooth(IOService *platform);
extern void ios6leo_register_alerts(IOService *platform);
extern "C" void ios6leo_register_audio(IOService *platform);
#endif
#if BOARD_CONFIG_ARMPBA8
extern void ios7lab_register_display(IOService *platform);
extern void ios7lab_register_hid_touch(IOService *platform);
extern void ios7lab_register_sd(IOService *platform);
#endif

void AppleARMPE::registerNVRAMController(IONVRAMController * caller)
{
    publishResource("IONVRAM");
}

bool AppleARMPE::start(IOService * provider)
{
    DTEntry entry;
    char *dtype;
    unsigned int size;

    IOLog("AppleARMPE::start: Welcome to the NeXT generation.\n");

    if (!super::start(provider)) {
        panic("IOPlatformExpert failed to start");
    }

    /* The provider is IOPlatformExpertDevice, queried by native Settings. */
#if defined(BOARD_CONFIG_QSD8250_LEO)
    if (!ios6leo_publish_about_model(provider))
        IOLog("Leo model-number publication failed\n");
#endif

    removeProperty(kIOPlatformMapperPresentKey);
    assert(IOService::getPlatform() == this);

    registerService();

    /*
     * Let these time out to let everything else initialize right. 
     */
#if 0
    publishResource("IONVRAM");
    publishResource("IORTC");
#endif

    OSData *        prop;
    bool        ok = false;

    prop = (OSData *) getProvider()->getProperty( gIODTModelKey );
    ok = (0 != prop);

    if( ok )
        populate_model_name((char *) prop->getBytesNoCopy());
    else
        populate_model_name("Power Macintosh");

#if BOARD_CONFIG_ARMPBA8
    ios7lab_register_display(this);
    ios7lab_register_hid_touch(this);
    ios7lab_register_sd(this);
#endif
#if defined(BOARD_CONFIG_QSD8250_LEO)
    /* Keep the inherited integer scale proven by the Home test. */
    /* Parent/cleanup only; publication follows root attestation. */
    (void)ios6leo_photos_integrity_start(this);
    ios7leo_register_display(this);
    ios7leo_prepare_root_file();
    ios6leo_prepare_wifi_controller();
    ios7leo_prepare_log_reader(); /* optional owned logger before rawmedia publication */
    ios7leo_register_sd(this);
    ios6leo_register_wifi_diagnostic(this); /* Explicit opt-in; no default radio work. */
    ios7leo_register_hid_touch(this);
    ios6leo_register_alerts(this); /* Motor for iOS alerts, charging light; only with leo_vib=1, leo_led=1. */
    ios6leo_register_battery_telemetry(this); /* Read-only; no charger/calibration writes. */
    (void)ios6leo_publish_plain_key_state(); /* Reads provisioned state only. */
    ios6leo_register_usb_serial(this); /* Polled debug serial; leo_usb=0 disables. */
    ios6leo_register_bluetooth(this); /* UART1DM HCI transport; only with leo_bt=1. */
    ios6leo_register_audio(this); /* PCM engine service; only with leo_audio=1. */
#endif
    return true;
}

const char *AppleARMPE::deleteList(void)
{
    return "";
}

const char *AppleARMPE::excludeList(void)
{
    return ("'chosen', 'memory', 'options', 'aliases'");
}

IOService *AppleARMPE::probe(IOService * provider, SInt32 * score)
{
    return this;
}

bool AppleARMPE::getMachineName(char *name, int maxLength)
{
    OSData *        prop;
    bool        ok = false;

    maxLength--;
    prop = (OSData *) getProvider()->getProperty( gIODTModelKey );
    ok = (0 != prop);

    if( ok )
        strlcpy( name, (const char *) prop->getBytesNoCopy(), maxLength );
    else 
        strlcpy( name, "Power Macintosh", maxLength );
    
    return(true);
}
