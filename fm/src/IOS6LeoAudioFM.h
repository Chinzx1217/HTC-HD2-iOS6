/* The way of the FM radio's sound. Part of IOS6LeoAudio.cpp; does nothing until IOS6LeoFM.h asks for it (leo_fm=1).
 *
 * Linux for the HD2 (qdsp6_1550/q6audio.c q6fm_open()): open the output path (codec and amplifier) as for music, then
 * enable_aux_loopback(1) (board-htcleo-acoustic.c) = dex_audio(0x51): the modem side connects the AUX input of the codec, where
 * the BCM4329's analogue output is wired, to that output; 0x52 disconnects it. The playback engine keeps the path open, with
 * silence when iOS plays nothing. The headset cable is the antenna, so the loudspeaker is only another output of the same path.
 *
 * DEX (dex_comm.c): WinCE style mailbox to the modem in the shared memory at physical 0x001efe00, doorbell A2M 4.
 *
 * SECOND SWITCH: leo_fm_aux=1. Without it nothing here writes to that memory or rings, whatever leo_fm says; the radio then runs
 * without sound and reports error 3.
 * What one command writes: 32-bit words at 0x001efe20 (0x51 or 0x52), 24, 00 (low byte 0x1c, bit 8 set, the rest as it was), 04, 08 (serial number), 30; nothing else.
 * Free: the modem copies the serial number to 0x001efe0c when it is done. Before a command both numbers have to be equal, waited
 * for at most one second, otherwise nothing is written (-5); after a command without an answer the next one is refused likewise.
 * Other writers: only the FM thread comes here, one command at a time. Sound, video decoder and proc_comm write in the same 1 MB,
 * but only into items of the modem's own table (and 0x00100000..3f); before every command that table is read, and if an item
 * reaches into 0x001efe00..3f nothing is written (-7). */
enum{DEX=0xefe00,DEX_BYTES=0x40,DEX_COMMAND=0x00,DEX_STATUS=0x04,DEX_SERIAL=0x08,DEX_CHECK=0x0c,DEX_DATA=0x20,DEX_RESULT=0x24,DEX_NOTIFY=0x28,DEX_DATA2=0x30,
 DEX_READY=0x3c,DEX_HAS_DATA=0x100,DEX_FAIL=0x200,DEX_AUDIO=0x1c,DEX_AUX_ON=0x51,DEX_AUX_OFF=0x52};
static bool dex_allowed(void){static int allowed=-1;if(allowed<0){int v=0;(void)PE_parse_boot_argn("leo_fm_aux",&v,sizeof(v));allowed=v==1;}return allowed==1;}
static bool dex_alone(void)
{
 for(uint32_t id=0;id<512U;id++){uint32_t size=0,at=smem_item(id,&size);if(at&&at<(uint32_t)DEX+DEX_BYTES&&at+size>(uint32_t)DEX)return false;}
 return true;
}
static bool dex_free(void){const uint64_t start=now_ns();while(sr32(DEX+DEX_CHECK)!=sr32(DEX+DEX_SERIAL)){if(now_ns()-start>=1000ULL*MS)return false;IOSleep(1);}return true;}
/* 0 good, -1 no answer in a second, -2 refused, -3 answer to something else, -4 not mapped, -5 not free, -6 switch off, -7 not alone. */
static int dex_audio(uint32_t what,uint32_t *status)
{
 if(!dex_allowed())return -6;
 if(what!=(uint32_t)DEX_AUX_ON&&what!=(uint32_t)DEX_AUX_OFF)return -2;
 if(!smem||!csr)return -4;
 if(!dex_alone())return -7;
 if(!dex_free())return -5;
 sw32(DEX+DEX_RESULT,0);sw32(DEX+DEX_STATUS,0);
 sw8(DEX+DEX_COMMAND,DEX_AUDIO);sw32(DEX+DEX_COMMAND,sr32(DEX+DEX_COMMAND)|DEX_HAS_DATA);  /* as msm_proc_comm for DEX: byte, then bit 8 */
 sw32(DEX+DEX_DATA,what);sw32(DEX+DEX_DATA2,0);
 const uint32_t number=sr32(DEX+DEX_SERIAL)+1U;sw32(DEX+DEX_SERIAL,number);
 csr[(0x400U+4U*4U)/4U]=1;fence();
 if(!dex_free())return -1;
 *status=sr32(DEX+DEX_STATUS);
 return (*status&0xffU)!=(uint32_t)DEX_AUDIO?-3:*status&DEX_FAIL?-2:0;
}
extern "C" int ios6leo_audio_fm_aux(int on,uint32_t *status){*status=0;return dex_audio(on?DEX_AUX_ON:DEX_AUX_OFF,status);}
/* Reads only. */
extern "C" void ios6leo_audio_fm_mailbox(char *out,unsigned cap)
{
 if(!smem){snprintf(out,cap,"fm d: shared memory not mapped yet, play a sound first\n");return;}
 snprintf(out,cap,"fm d: command=%x status=%x serial=%x check=%x data=%x result=%x notify=%x ready=%x, modem %x\n",sr32(DEX+DEX_COMMAND),sr32(DEX+DEX_STATUS),
  sr32(DEX+DEX_SERIAL),sr32(DEX+DEX_CHECK),sr32(DEX+DEX_DATA),sr32(DEX+DEX_RESULT),sr32(DEX+DEX_NOTIFY),sr32(DEX+DEX_READY),sr32(0xef230U));
}
/* Path open and kept open, or left to the music again. Can be called again and again. */
extern "C" int ios6leo_audio_fm(int on,int speaker)
{
 if(!engineLock)return LEO_AUDIO_E_DISABLED;
 int r=0;
 IOLockLock(engineLock);
 fmPath=on!=0;fmSpeaker=on&&speaker;
 if(on&&!engAlive){
  if(!engShared){                                  /* as eng_open(): the plug-in has not been here yet */
   const uint32_t bytes=LEO_AUDIO_SHM_BYTES+(micMode?LEO_AUDIO_MIC_FRAMES*2U:0U);
   IOBufferMemoryDescriptor *m=IOBufferMemoryDescriptor::withOptions(kIODirectionInOut|kIOMemoryKernelUserShared,bytes,4096);
   uint8_t *va=m?(uint8_t *)m->getBytesNoCopy():0;
   if(!va){if(m)m->release();r=LEO_AUDIO_E_MAP;}
   else{for(uint32_t i=0;i<bytes;i++)va[i]=0;engShared=m;engHeader=(volatile uint32_t *)va;engRing=va+LEO_AUDIO_SHM_HEADER_BYTES;}
  }
  if(!r){
   if(engState==LEO_AUDIO_STATE_ERROR&&now_ns()-engErrorAt<(uint64_t)ENG_RETRY_MS*MS)r=LEO_AUDIO_E_BUSY;
   else if(!cap_engine())r=LEO_AUDIO_E_MAP;
  }
 }
 IOLockUnlock(engineLock);
 return r;
}
/* out: [0] number of the run whose path is open for FM (0 = not open), [1] headphones contact 0 not known 1 out 2 in,
 * [2] volume of iOS 0..32768, [3] state of the engine, [4] its last error, [5] 1 = headphones are the output */
extern "C" void ios6leo_audio_fm_state(uint32_t out[6])
{
 out[0]=fmRun;out[1]=jackMode==1&&gpio1?(gpio1[0x864/4]&(1U<<(145U-122U))?1U:2U):jackMode==2?2U:0U;
 out[2]=engGain;out[3]=engState;out[4]=(uint32_t)engError;out[5]=engHeader?engHeader[LEO_AUDIO_SHM_JACK]:0U;
}
