/* The two vibrations at the start of the phone. Part of IOS6LeoAlerts.cpp, uses its motor and its lock.
 * iOS makes them itself (ConnectedToPower: 400 ms on, 100 ms off, for 1 s), but only when a cable is in while SpringBoard starts: it
 * takes that for "just connected". Without a cable there is no request at all. With leo_vib_start=1 the same two pulses then come from here.
 * iOS asks after the 4th and before the 5th picture of SpringBoard; so look at the second tick (1 to 2 s) after the 5th picture.
 * Once per start of the phone, never after a respring; the switch "Vibration" counts. Nothing waits for this. */
extern "C" void ios6leo_fps_stats(uint32_t out[16]);
enum{VS_WAIT,VS_IOS,VS_HERE,VS_OFF,VS_PICTURES=5};
static int vibStart;static unsigned vsState,vsTicks,vsPulses;static uint32_t vsAt;

static void vibStartTick(void)
{
 if(vibStart<=0||vsState!=VS_WAIT||!vibBoot)return;
 if(vsTicks<2U){
  uint32_t pictures[16];ios6leo_fps_stats(pictures);
  if(pictures[1]<VS_PICTURES||++vsTicks<2U)return;
 }
 if(!IOLockTryLock(vibLock))return;                            /* busy: the next second */
 if(vibAllowed&&vibActive){IOLockUnlock(vibLock);return;}      /* still vibrating: count it when it is over */
 vsAt=(uint32_t)(nowNs()/1000000ULL);vsPulses=vibPulses;
 if(!vibAllowed)vsState=VS_OFF;
 else if(vibPulses)vsState=VS_IOS;
 else{
  vibSegment[0].on=true;vibSegment[0].ms=400;vibSegment[1].on=false;vibSegment[1].ms=100;vibSegment[2].on=true;vibSegment[2].ms=400;
  vibCount=3;vibRepeat=false;vibPid=0;vibAt=0;vibSteady=0;vibLimit=nowNs()+2000000000ULL;
  vsState=VS_HERE;vibActive=true;stepLocked();
 }
 IOLockUnlock(vibLock);
 IOLog("leo-vib: start of the phone: %s, at %u ms, pulses before %u\n",vsState==VS_IOS?"iOS has vibrated (cable)":
  vsState==VS_HERE?"no request from iOS, two pulses from the kernel":"switch is off, nothing",(unsigned)vsAt,vsPulses);
}
static const char *vibStartText(void)
{
 return vibStart<=0?"unused":vsState==VS_IOS?"ios":vsState==VS_HERE?"kernel":vsState==VS_OFF?"switch-off":"waiting";
}
