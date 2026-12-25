/* The sound of a telephone call on the HD2. Included in IOS6LeoAudio.cpp behind IOS6LeoCall.h, uses that file's DSP calls.
 *
 * No sample passes through this processor: modem and DSP exchange the speech themselves. What we do is open the way to the ear and from the
 * microphone, load both calibration tables and unmute the DSP's voice device. Documentation: the HD2's Linux (qdsp6_1550/q6audio.c,
 * q6voice_open and audio_rx/tx_path_enable; audio_ctl.c, AUDIO_START_VOICE). Every step but the voice device is one that playback and the
 * microphone already do here. NOT RUN ON THE PHONE.
 *
 * One run holds audioLock, so iOS's playback waits (its engine stays "starting") and goes on by itself after the call. Without leo_call
 * nobody ever wants a voice path: no thread, and voiceWanted stays false. */
#define DEVICE_VOICE 0x0108df3cU
#define DEVICE_SPKR_PHONE_MIC 0x01081512U
#define ADIE_PATH_SPEAKER_TX 0x010740fcU
enum{VOICE_POLL_MS=20,VOICE_ENGINE_MS=3000};
static IOLock *voiceLock;static bool voiceRuns;static unsigned voiceOut,voiceMuted,voiceLevel,voiceState,voiceIs,voiceFailedOut;
struct LeoVoiceRun{LeoRun rx;bool txClock,txBias,txPath,unmuted;uint32_t rxDevice,txDevice;};

/* millibel, inside the Leo ranges of board-htcleo-audio.c; the first step is the one of the earpiece test */
static int voice_volume(const LeoVoiceRun *v,unsigned level)
{
 static const int16_t ear[LEO_CALL_LEVELS]={-2000,-1600,-1200,-900,-600,-300,0},loud[LEO_CALL_LEVELS]={-1500,-1200,-900,-600,-300,0,300};
 uint32_t w[5]={0,0,v->rxDevice,(uint32_t)(int32_t)(v->rxDevice==DEVICE_SPKR_MONO?loud:ear)[level<(unsigned)LEO_CALL_LEVELS?level:0U],0};
 return audio_ioctl(&sControl,IOCTL_SET_DEVICE_VOL,w,20);
}
static int voice_mute(uint32_t device,uint32_t path,uint32_t muted)
{
 uint32_t w[5]={0,0,device,path,muted};return audio_ioctl(&sControl,IOCTL_SET_DEVICE_MUTE,w,20);
}
static int voice_switch(uint32_t device,uint32_t type)
{
 uint32_t change[5]={0,0,device,device,type};int r;
 if((r=audio_ioctl(&sControl,IOCTL_SWITCH_PREPARE,change,18))||(r=audio_ioctl(&sControl,IOCTL_SWITCH_STANDBY,0,0))||(r=audio_ioctl(&sControl,IOCTL_SWITCH_COMMIT,0,0)))fail_status(r);
 return r;
}
static int voice_codec(uint32_t which,uint32_t path,uint32_t rate)
{
 int r;
 if((r=dal_f1(&dAdie,ADIE_OP_SET_PATH,path,which))||(r=dal_f1(&dAdie,ADIE_OP_SET_FREQ_PLAN,which,rate))||
    (r=dal_f1(&dAdie,ADIE_OP_PROCEED,which,0x0100))||(r=dal_f1(&dAdie,ADIE_OP_PROCEED,which,0x1000)))fail_status(r);
 return r;
}
static int voice_open(LeoVoiceRun *v,unsigned out,unsigned level,unsigned muted)
{
 int r=bring_up();if(r)return r;
 const bool loud=out==(unsigned)LEO_CALL_OUT_SPEAKER;
 v->rx.headset=!loud&&jack_in();v->rx.ear=!loud&&!v->rx.headset;
 v->rxDevice=v->rx.ear?DEVICE_HANDSET_SPKR:v->rx.headset?DEVICE_HEADSET_STEREO:DEVICE_SPKR_MONO;
 v->txDevice=loud?DEVICE_SPKR_PHONE_MIC:DEVICE_HANDSET_MIC;     /* one microphone, two ways to treat it (echo) */
 last[0]=5;
 if(clock_call(PCOM_CLK_REGIME_SEC_SEL_SPEED,50,9)||clock_call(PCOM_CLK_REGIME_SEC_ENABLE,50,0))return LEO_AUDIO_E_CLOCK;
 v->rx.clockOn=true;v->rx.clock=50;
 last[0]=6;
 if((r=dal_f0(&dAdie,DAL_OP_OPEN,0))){fail_status(r);return LEO_AUDIO_E_CODEC;}
 v->rx.adieOn=true;v->rx.adiePath=0;
 if(voice_codec(0,v->rx.ear?ADIE_PATH_HANDSET_RX:v->rx.headset?ADIE_PATH_HEADSET_RX:ADIE_PATH_SPEAKER_RX,48000))return LEO_AUDIO_E_CODEC;
 last[0]=7;
 acdb_update(v->rx.ear?602:v->rx.headset?605:607,48000,v->rxDevice,0);
 if((r=voice_volume(v,level))){fail_status(r);return LEO_AUDIO_E_ROUTE;}                 /* before anything can be heard */
 if(voice_switch(v->rxDevice,0))return LEO_AUDIO_E_ROUTE;
 v->rx.speakerOn=true;amp_enable(&v->rx,true);
 last[0]=8;
 if(clock_call(PCOM_CLK_REGIME_SEC_SEL_SPEED,52,1)||clock_call(PCOM_CLK_REGIME_SEC_ENABLE,52,0))return LEO_AUDIO_E_CLOCK;
 v->txClock=true;v->txBias=true;mic_bias(true);
 last[0]=9;
 v->txPath=true;
 if(voice_codec(1,loud?ADIE_PATH_SPEAKER_TX:ADIE_PATH_HANDSET_TX,8000))return LEO_AUDIO_E_CODEC;
 acdb_update(507,8000,v->txDevice,8000);
 if(voice_switch(v->txDevice,0x100U))return LEO_AUDIO_E_ROUTE;
 if((r=voice_mute(v->txDevice,1,muted))){fail_status(r);return LEO_AUDIO_E_ROUTE;}
 last[0]=10;
 if((r=voice_mute(DEVICE_VOICE,0,0))){fail_status(r);return LEO_AUDIO_E_ROUTE;}
 v->unmuted=true;last[0]=11;
 return 0;
}
/* Closes what is open, also after a failure in the middle. The microphone goes first. */
static void voice_close(LeoVoiceRun *v)
{
 if(v->unmuted)(void)voice_mute(DEVICE_VOICE,0,1);
 if(v->txBias)mic_bias(false);
 if(v->txPath){(void)dal_f1(&dAdie,ADIE_OP_PROCEED,1,0x0750);(void)dal_f1(&dAdie,ADIE_OP_PROCEED,1,0x0600);}
 if(v->txClock)(void)clock_call(PCOM_CLK_REGIME_SEC_DISABLE,52,0);
 teardown(&v->rx);
}
static void voice_thread(void *,wait_result_t)
{
 for(;;){
  IOLockLock(audioLock);
  last_reset();
  LeoVoiceRun v;bzero(&v,sizeof(v));
  IOLockLock(voiceLock);unsigned out=voiceOut,level=voiceLevel,muted=voiceMuted;IOLockUnlock(voiceLock);
  int r=voice_open(&v,out,level,muted);
  if(!r){
   IOLockLock(voiceLock);voiceState=LEO_CALL_VOICE_ON;voiceIs=v.rx.headset?(unsigned)LEO_CALL_OUT_HEADSET:out;IOLockUnlock(voiceLock);
   ALOG("call: sound on, way %u",out);
   for(unsigned moved=0;;){
    service();IOSleep(VOICE_POLL_MS);
    IOLockLock(voiceLock);const bool on=voiceWanted;const unsigned o=voiceOut,l=voiceLevel,m=voiceMuted;IOLockUnlock(voiceLock);
    if(!on||o!=out)break;
    if(out!=(unsigned)LEO_CALL_OUT_SPEAKER){moved=jack_in()!=v.rx.headset?moved+1U:0U;if(moved>=10U)break;}   /* the plug: 0.2 s */
    if(m!=muted){muted=m;(void)voice_mute(v.txDevice,1,muted);}
    if(l!=level){level=l;(void)voice_volume(&v,level);}
    if(dspLost)break;
   }
   if(dspLost)r=LEO_AUDIO_E_CONTROL;
  }
  if(r)ALOG("call: NO SOUND, result=%d stage=%u status=%x",r,last[0],last[1]);
  voice_close(&v);
  /* playback sets the earpiece's and the headphones' volume for itself, except this one */
  if(v.rxDevice==DEVICE_HEADSET_STEREO){uint32_t w[5]={0,0,DEVICE_HEADSET_STEREO,(uint32_t)-600,0};(void)audio_ioctl(&sControl,IOCTL_SET_DEVICE_VOL,w,20);}
  if(v.rxDevice==DEVICE_SPKR_MONO){uint32_t w[5]={0,0,DEVICE_SPKR_MONO,0,0};(void)audio_ioctl(&sControl,IOCTL_SET_DEVICE_VOL,w,20);}
  IOLockUnlock(audioLock);
  IOLockLock(voiceLock);
  const bool again=voiceWanted&&(!r||voiceOut!=out);
  voiceState=again?LEO_CALL_VOICE_STARTING:r&&voiceWanted?LEO_CALL_VOICE_FAILED:LEO_CALL_VOICE_OFF;
  if(!again){voiceFailedOut=out;voiceRuns=false;}
  IOLockUnlock(voiceLock);
  if(!again)break;
 }
 thread_terminate_self();
}
/* From the cell thread, often. After a failure nothing is tried again until the call ends or the person chooses another way. */
extern "C" void ios6leo_voice_want(int on,unsigned out,unsigned muted,unsigned level)
{
 if(!voiceLock){if(!on)return;voiceLock=IOLockAlloc();if(!voiceLock)return;}
 IOLockLock(voiceLock);
 voiceWanted=on!=0;voiceOut=out;voiceMuted=muted?1U:0U;voiceLevel=level;
 if(!on&&!voiceRuns)voiceState=LEO_CALL_VOICE_OFF;
 if(on&&!voiceRuns&&audioLock&&!(voiceState==(unsigned)LEO_CALL_VOICE_FAILED&&voiceFailedOut==out)){
  thread_t t=THREAD_NULL;voiceRuns=true;voiceState=LEO_CALL_VOICE_STARTING;
  if(kernel_thread_start_priority(voice_thread,0,IOS6_LEO_BACKGROUND_THREAD_PRIORITY,&t)==KERN_SUCCESS)thread_deallocate(t);
  else{voiceRuns=false;voiceState=LEO_CALL_VOICE_FAILED;voiceFailedOut=out;}
 }
 IOLockUnlock(voiceLock);
}
extern "C" unsigned ios6leo_voice_now(unsigned *out)
{
 if(!voiceLock)return LEO_CALL_VOICE_OFF;
 IOLockLock(voiceLock);const unsigned s=voiceState;if(out)*out=voiceIs;IOLockUnlock(voiceLock);
 return s;
}
