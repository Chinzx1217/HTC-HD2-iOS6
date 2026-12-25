/* HTC HD2 FM radio: the receiver inside the BCM4329. Part of IOS6LeoBluetooth.cpp, only with leo_fm=1 (and leo_bt=1).
 *
 * Commands: HCI vendor command FC15, parameters register, 1 read / 0 write, then the bytes to write or the number of bytes to
 * read; the answer is a Command Complete with status, register, 1/0, bytes. Order of the writes, register names and the RDS
 * blocks: Broadcom's own Linux driver (drivers/bluetooth/broadcom/v4l2_fm_driver, GPL v2: fmdrv_main.h, fmdrv_main.c fmc_enable(),
 * fmdrv_rx.c init_start_search()) and radio-bcm2048.c of Linux 4.9 for the same register block. Values that Broadcom's file
 * takes from a header that is not public come from radio-bcm2048.c: search threshold 0x64, audio route DAC 0x10 | left 0x04 |
 * right 0x08, mute 0x02, 75 us 0x40.
 * Sound: analogue out of the chip -> AUX input of the codec -> amplifier, switched by the modem (IOS6LeoAudioFM.h).
 *
 * Bluetooth is not disturbed: our commands go into the same transmit ring, only between two whole packets of BTServer and only
 * when none of its commands waits for an answer; answers to FC15 and the FM event (FF 08) are taken out before BTServer reads.
 * With Bluetooth switched off the chip is powered for FM alone; when Bluetooth comes on it gets a chip that was really switched
 * off and on, as without FM, and FM sets itself up again afterwards.
 *
 * Users: service "leo-fm", IORegistryEntrySetCFProperties with a dictionary of numbers:
 *   on 0/1, khz 87500..108000, seek 1 up / 2 down, speaker 0/1, mute 0/1, us 0/1 (75 us), mono 0/1, look 1 (only refresh the properties).
 * A program that switched it on and is gone takes the radio with it. Properties: state 0 off 1 starting 2 on 3 tuning 4 seeking,
 * error, khz, rssi, stereo, jack, speaker, mute, mono, ps, rt, pi, nofind,
 * done (tunings and searches finished). */

/* FM CORE BEGIN (fm/test/core_test.cpp runs this part on the PC) */
enum{FM_LOW=87500,FM_HIGH=108000,FM_BASE=64000,FM_STEP=100};
enum{R_SYS=0x00,R_CTRL=0x01,R_RDS0=0x02,R_AUD0=0x05,R_SCH0=0x07,R_TUNE=0x09,R_FREQ=0x0a,R_FMRSSI=0x0f,R_MASK=0x10,R_FLAG=0x12,R_WLINE=0x14,
 R_REV=0x28,R_RDS=0x80,R_VOL=0xf8,R_BOUND=0xfb,R_METHOD=0xfc,R_SSTEP=0xfd,R_PRESETS=0xfe};
enum{FM_RDS_MOST=240};
static unsigned fm_packet(uint8_t *out,uint8_t reg,bool read,const uint8_t *data,unsigned n){
 out[0]=1;out[1]=0x15;out[2]=0xfc;out[3]=(uint8_t)(n+2U);out[4]=reg;out[5]=read?1U:0U;
 for(unsigned i=0;i<n;i++)out[6U+i]=data[i];
 return 6U+n;
}
/* A whole event 04 code length ...: 0 not ours, 1 answer to FC15, 2 FM interrupt event. */
static unsigned fm_kind(const uint8_t *p,unsigned have){
 if(have>=6U&&p[1]==0x0eU&&p[4]==0x15U&&p[5]==0xfcU)return 1;
 if(have>=4U&&p[1]==0xffU&&p[3]==0x08U)return 2;
 return 0;
}
static uint32_t fm_in_band(uint32_t khz){
 if(khz<(uint32_t)FM_LOW)khz=FM_LOW;
 if(khz>(uint32_t)FM_HIGH)khz=FM_HIGH;
 return (khz+FM_STEP/2U)/FM_STEP*FM_STEP;
}
static uint32_t fm_next(uint32_t khz,bool up){return up?(khz+FM_STEP>(uint32_t)FM_HIGH?(uint32_t)FM_LOW:khz+FM_STEP):(khz<(uint32_t)(FM_LOW+FM_STEP)?(uint32_t)FM_HIGH:khz-FM_STEP);}
struct FmRds{
 uint8_t ps[8],ps2[8],rt[64];uint16_t pi,pi2;uint8_t b[2],c[2];
 uint8_t have,psSeen,rtFlag,rtLen;uint32_t groups,bad;bool changed;
};
static void fm_rds_clear(FmRds *r){
 uint8_t *p=(uint8_t *)r;for(unsigned i=0;i<sizeof(*r);i++)p[i]=0;
 for(unsigned i=0;i<8U;i++)r->ps[i]=' ';
 r->rtFlag=0xff;r->changed=true;
}
static uint8_t fm_rds_char(uint8_t c){return c>=0x20U&&c!=0x7fU?c:(uint8_t)' ';}
/* block 0..3 = A..D, 4 = C' ; bad = could not be corrected */
static void fm_rds_block(FmRds *r,unsigned block,bool bad,uint8_t hi,uint8_t lo){
 if(block==0U){                                   /* PI: taken when it comes twice */
  r->have=0;if(bad)return;
  uint16_t pi=(uint16_t)((hi<<8)|lo);if(pi==r->pi2&&pi!=r->pi){r->pi=pi;r->changed=true;}
  r->pi2=pi;return;
 }
 if(bad){r->bad++;r->have=0;return;}
 if(block==1U){r->b[0]=hi;r->b[1]=lo;r->have=1;return;}
 if(block==2U||block==4U){if(r->have==1U){r->c[0]=hi;r->c[1]=lo;r->have=3;}return;}
 if(block!=3U)return;
 const uint8_t have=r->have;r->have=0;if(!(have&1U))return;
 const unsigned group=r->b[0]>>3;r->groups++;
 if(group<=1U){                                   /* 0A, 0B: programme name, two characters; shown when the same came twice */
  const unsigned at=(r->b[1]&3U)*2U;const uint8_t a=fm_rds_char(hi),z=fm_rds_char(lo);
  if((r->psSeen&(1U<<(at/2U)))&&r->ps2[at]==a&&r->ps2[at+1U]==z&&(r->ps[at]!=a||r->ps[at+1U]!=z)){r->ps[at]=a;r->ps[at+1U]=z;r->changed=true;}
  r->ps2[at]=a;r->ps2[at+1U]=z;r->psSeen|=(uint8_t)(1U<<(at/2U));
 }else if(group==4U&&have==3U){                   /* 2A: radio text, four characters; the A/B bit changes with a new text */
  const uint8_t flag=(r->b[1]>>4)&1U;const unsigned at=(r->b[1]&15U)*4U;
  if(flag!=r->rtFlag){r->rtFlag=flag;r->rtLen=0;for(unsigned i=0;i<64U;i++)r->rt[i]=' ';r->changed=true;}
  const uint8_t text[4]={r->c[0],r->c[1],hi,lo};
  for(unsigned i=0;i<4U;i++){
   if(text[i]==0x0dU){for(unsigned k=at+i;k<64U;k++)r->rt[k]=' ';if(r->rtLen!=at+i){r->rtLen=(uint8_t)(at+i);r->changed=true;}break;}
   const uint8_t c=fm_rds_char(text[i]);if(r->rt[at+i]!=c){r->rt[at+i]=c;r->changed=true;}
   if(r->rtLen<at+i+1U)r->rtLen=(uint8_t)(at+i+1U);
  }
 }
}
/* What register 80 gives: three bytes for a block, 7c ff ff behind the last one. Returns the blocks taken. */
static unsigned fm_rds_fifo(FmRds *r,const uint8_t *p,unsigned n){
 unsigned count=0;
 for(;n>=3U;n-=3U,p+=3){
  if(p[0]==0x7cU&&p[1]==0xffU&&p[2]==0xffU)break;
  if(!p[0]&&!p[1]&&!p[2])continue;                /* nothing there */
  fm_rds_block(r,(p[0]&0xf0U)>>4,(p[0]&0x0cU)==0x0cU,p[1],p[2]);count++;
 }
 return count;
}
/* FM CORE END */

extern "C" {
int ios6leo_audio_fm(int on,int speaker);
void ios6leo_audio_fm_state(uint32_t out[6]);
int ios6leo_audio_fm_aux(int on,uint32_t *status);
void ios6leo_audio_fm_mailbox(char *out,unsigned cap);
int ios6leo_check_jack(void);
struct proc *proc_find(int);
int proc_rele(struct proc *);
}
enum{FM_OFF=0,FM_STARTING,FM_ON,FM_TUNING,FM_SEEKING};
enum{FM_E_CHIP=1,FM_E_SOUND=2,FM_E_AUX=3};
enum{FM_NO_PLUG_S=600,FM_FORCE_MS=2000,FM_TRIES=3};
static IOLock *fmLock;static IOService *fmService;
/* wishes, under fmLock */
static bool fmWant,fmKick,fmWantSpeaker,fmWantMute,fmWantUs,fmWantMono,fmAnyJack,fmWantDump;
static uint32_t fmWantKhz;static unsigned fmWantSeek;static int fmPid,fmWantVolume=-1;static uint8_t fmLimit=0x64;
/* state, written by the FM thread */
static volatile uint32_t fmState,fmError,fmKhz=FM_LOW,fmStereo,fmNoFind,fmDone,fmSets,fmCalls,fmLate,fmSetups,fmRdsReads,fmAuxStatus,fmRevision;static volatile int fmRssi;
static FmRds fmRds;static int fmVolumeNow,fmAudNow,fmCtrlNow;static uint32_t fmAuxRun;static bool fmJack;
static uint8_t fmAnswer[260];static unsigned fmAnswerLen;static bool fmGot,fmWait;static volatile bool fmEvent;

/* A whole event lies in the receive ring from rxPacket on (rx_push). True: it was ours and is out of the ring. */
static bool fm_take(void){
 if(!fmOn)return false;
 uint8_t p[6];const uint32_t have=btRx->head-rxPacket;
 for(unsigned i=0;i<6U;i++)p[i]=i<have?btRx->data[(rxPacket+i)&(BT_RING-1U)]:0;
 const unsigned kind=fm_kind(p,have);
 if(!kind){if((p[1]==0x0eU&&have>=6U&&(p[4]|p[5]))||p[1]==0x0fU)fmHostAt=0;return false;}
 IOLockLock(btLock);
 if(kind==2U)fmEvent=true;
 else if(fmWait){
  fmAnswerLen=have<sizeof(fmAnswer)?have:(unsigned)sizeof(fmAnswer);
  for(unsigned i=0;i<fmAnswerLen;i++)fmAnswer[i]=btRx->data[(rxPacket+i)&(BT_RING-1U)];
  fmWait=false;fmGot=true;IOLockWakeup(btLock,&fmGot,true);
 }else fmLate++;
 IOLockUnlock(btLock);
 btRx->head=rxPacket;
 return true;
}
static bool fm_chip_ready_locked(uint64_t t){return btReady&&btUp&&btPower&&btResetN&&!btNeedLoad&&!btLoading&&t>=btTxHold;}
/* btoff held open = Bluetooth is off. FM powers the chip for itself once that has been so for a moment. btLock held. */
static void fm_force_locked(uint64_t t){
 if(fmHold&&!fmForce&&btOffOpen&&!btPower&&t-btNodeAt>=(uint64_t)FM_FORCE_MS*1000000ULL){fmForce=true;bt_kick_locked();}
}
/* 0 = good, -1 = no chip, -2 = no answer, else the status byte. *got = bytes read. */
static int fm_call(uint8_t reg,bool read,const uint8_t *data,unsigned n,uint8_t *out,unsigned cap,unsigned *got){
 uint8_t p[16];const unsigned size=fm_packet(p,reg,read,data,n);const uint64_t start=now();int result=-2;
 if(got)*got=0;
 IOLockLock(btLock);
 for(;;){
  const uint64_t t=now();
  if(fm_chip_ready_locked(t)&&!txHdr&&!txBody&&(!fmHostAt||t-fmHostAt>1000000000ULL)&&BT_RING-(btTx->head-btTx->tail)>=size)break;
  if(t-start>1500000000ULL){IOLockUnlock(btLock);return -1;}
  IOLockUnlock(btLock);IOSleep(2);IOLockLock(btLock);
 }
 for(unsigned i=0;i<size;i++)btTx->data[(btTx->head+i)&(BT_RING-1U)]=p[i];
 btTx->head+=size;fmGot=false;fmWait=true;fmCalls++;bt_kick_locked();
 AbsoluteTime deadline;clock_interval_to_deadline(1000,kMillisecondScale,&deadline);
 while(!fmGot)if(IOLockSleepDeadline(btLock,&fmGot,deadline,THREAD_UNINT)==THREAD_TIMED_OUT)break;
 fmWait=false;
 if(fmGot){                                       /* 04 0e len credits 15 fc status reg rw data */
  result=fmAnswerLen>=7U?(int)fmAnswer[6]:255;
  if(!result&&read){
   if(fmAnswerLen<10U||fmAnswer[7]!=reg)result=255;
   else{unsigned count=fmAnswerLen-9U;if(count>cap)count=cap;for(unsigned i=0;i<count;i++)out[i]=fmAnswer[9U+i];if(got)*got=count;}
  }
 }
 IOLockUnlock(btLock);
 return result;
}
static int fm_set1(uint8_t reg,uint8_t v){return fm_call(reg,false,&v,1,0,0,0);}
static int fm_set2(uint8_t reg,uint32_t v){const uint8_t b[2]={(uint8_t)v,(uint8_t)(v>>8)};return fm_call(reg,false,b,2,0,0,0);}
static int fm_get(uint8_t reg,uint8_t want,uint8_t *out,unsigned *got=0){
 unsigned count=0;const int r=fm_call(reg,true,&want,1,out,want,&count);if(got)*got=count;return r?r:count?0:255;
}
static void fm_publish(void){
 if(!fmService)return;
 fmService->setProperty("state",fmState,32);fmService->setProperty("error",fmError,32);fmService->setProperty("khz",fmKhz,32);
 fmService->setProperty("rssi",(unsigned long long)(uint32_t)fmRssi,32);fmService->setProperty("stereo",fmStereo,32);
 fmService->setProperty("speaker",fmWantSpeaker?1ULL:0ULL,32);fmService->setProperty("mute",fmWantMute?1ULL:0ULL,32);
 fmService->setProperty("nofind",fmNoFind,32);fmService->setProperty("done",fmDone,32);fmService->setProperty("mono",fmWantMono?1ULL:0ULL,32);
 uint32_t s[6];ios6leo_audio_fm_state(s);fmService->setProperty("jack",(unsigned long long)s[1],32);
}
static void fm_publish_rds(void){
 if(!fmService||!fmRds.changed)return;
 fmRds.changed=false;
 fmService->setProperty("ps",fmRds.ps,8);fmService->setProperty("rt",fmRds.rt,64);
 fmService->setProperty("rtlen",(unsigned long long)fmRds.rtLen,32);fmService->setProperty("pi",(unsigned long long)fmRds.pi,32);
}
static void fm_state(uint32_t s){fmState=s;fm_publish();}
static bool fm_wanted(void){IOLockLock(fmLock);bool w=fmWant;IOLockUnlock(fmLock);return w;}
static bool fm_newer(void){IOLockLock(fmLock);bool w=!fmWant||fmWantKhz||fmWantSeek;IOLockUnlock(fmLock);return w;}

static int fm_audio(bool quiet){
 const int v=0x1c|(quiet?0x02:0)|(fmWantUs?0x40:0);
 if(v==fmAudNow)return 0;
 const int r=fm_set2(R_AUD0,(uint32_t)v);if(!r)fmAudNow=v;
 return r;
}
/* Europe/America band; stereo by itself, or fmdrv_rx.c fm_rx_set_audio_mode() for mono: switch bit 3 alone. */
static int fm_mode(void){
 const int v=fmWantMono?0x08:0x02;
 if(v==fmCtrlNow)return 0;
 const int r=fm_set1(R_CTRL,(uint8_t)v);if(!r)fmCtrlNow=v;
 return r;
}
/* fmc_enable(): on, 300 ms, RDS control, band, audio, step; then the depth of the RDS store. Silent until fm_audio(false). */
static int fm_setup(void){
 int r;static const uint8_t none[4]={0,0,0,0};uint8_t b[2];
 fmAudNow=fmVolumeNow=fmCtrlNow=-1;fmSetups++;
 IOLockLock(btLock);fmGen=btGen;IOLockUnlock(btLock);
 if((r=fm_set1(R_SYS,3)))return r;                 /* FM on, RDS on */
 IOSleep(300);
 if((r=fm_audio(true)))return r;
 if(!fm_get(R_REV,1,b))fmRevision=b[0];
 if((r=fm_set1(R_RDS0,2)))return r;                /* RDS (not the American RBDS), store emptied */
 (void)fm_call(R_BOUND,false,none,4,0,0,0);        /* no limits of our own: 87.5 to 108 */
 if((r=fm_mode()))return r;
 (void)fm_set2(R_SSTEP,FM_STEP);
 (void)fm_set1(R_WLINE,24);                        /* six groups, about half a second */
 return 0;
}
/* init_start_search() and the wait for its end. 0 found, 1 not found, 2 given up for a newer wish, below 0 chip. */
static int fm_search(uint32_t khz,uint8_t mode,bool up){
 int r;uint8_t f[2]={0,0};
 if(mode==2U){
  if((r=fm_set1(R_METHOD,0))||(r=fm_set1(R_PRESETS,0))||(r=fm_set1(R_SCH0,(uint8_t)(fmLimit&0x7fU)|(up?0x80U:0U))))return -1;
 }
 if((r=fm_set2(R_FREQ,khz-FM_BASE))||(r=fm_get(R_FLAG,2,f))||(r=fm_set2(R_MASK,0x0003)))return -1;
 fmEvent=false;if((r=fm_set1(R_TUNE,mode)))return -1;
 const uint64_t start=now(),limit=(mode==2U?20000ULL:1500ULL)*1000000ULL;
 do{
  for(unsigned i=0;i<(mode==2U?10U:2U)&&!fmEvent;i++)IOSleep(10);
  fmEvent=false;
  if(fm_get(R_FLAG,2,f))return -1;
  if(f[0]&3U){fmStereo=f[0]&0x60U?1U:0U;return f[0]&2U?1:0;}
  if(mode==2U&&fm_newer()){(void)fm_set1(R_TUNE,0);return 2;}
 }while(now()-start<limit);
 (void)fm_set1(R_TUNE,0);
 return 1;
}
static bool fm_where(void){
 uint8_t b[2];unsigned n=0;
 if(fm_get(R_FREQ,2,b,&n)||n<2U)return false;
 fmKhz=fm_in_band(FM_BASE+(uint32_t)b[0]+((uint32_t)b[1]<<8));
 if(!fm_get(R_FMRSSI,1,b))fmRssi=(int)(int8_t)b[0];
 return true;
}
static int fm_after(void){
 fm_rds_clear(&fmRds);(void)fm_where();
 const int r=fm_set1(R_RDS0,2);(void)fm_set2(R_MASK,0x0200);   /* store emptied; event when it is filled */
 fm_publish_rds();return r;
}
static int fm_tune(uint32_t khz){
 fmNoFind=0;fm_state(FM_TUNING);
 int r=fm_search(khz,1,true);
 if(r>=0){fmKhz=khz;r=fm_after();}fmDone++;       /* "failed" only says that nothing strong is there */
 fm_state(FM_ON);return r<0?r:0;
}
static int fm_seek(bool up){
 const uint32_t from=fmKhz;
 fm_state(FM_SEEKING);(void)fm_audio(true);
 int r=fm_search(fm_next(from,up),2,up);
 if(r==1)r=fm_search(up?FM_LOW:FM_HIGH,2,up);      /* the end of the band was reached: once more from the other end */
 if(r==0&&!fm_where())r=-1;
 fmNoFind=r==1?1U:0U;
 if(r==1){const int back=fm_search(from,1,true);if(back<0)r=back;fmKhz=from;}
 if(r>=0&&fm_after())r=-1;
 fmDone++;fm_state(FM_ON);return r<0?r:0;
}
/* Sound path of the phone, headphones contact, volume (it follows the volume of iOS). */
static bool fm_sound(void){
 uint32_t s[6];ios6leo_audio_fm_state(s);
 fmJack=s[1]==2U||fmAnyJack;
 if(!s[0]&&s[3]!=1U)(void)ios6leo_audio_fm(1,fmWantSpeaker);       /* the run ended (an error): again, it keeps its own pause */
 if(s[0]&&s[0]!=fmAuxRun){                         /* a new run of the output: AUX has to be switched on for it */
  fmAuxRun=s[0];uint32_t status=0;const int r=ios6leo_audio_fm_aux(1,&status);fmAuxStatus=status;
  if(r){fmError=FM_E_AUX;IOLog("leo-fm: AUX input not switched on, r=%d status=%x\n",r,(unsigned)status);}else if(fmError==(uint32_t)FM_E_AUX)fmError=0;
 }
 if(s[0]&&fmError==(uint32_t)FM_E_SOUND)fmError=0;
 int volume=fmWantVolume>=0?fmWantVolume:(int)(s[2]>>7);if(volume>255)volume=255;
 if(volume!=fmVolumeNow&&!fm_set2(R_VOL,(uint32_t)volume))fmVolumeNow=volume;
 return s[0]!=0;
}
static void fm_let_go(void){
 IOLockLock(btLock);fmHold=false;fmHostAt=0;
 if(fmForce){fmForce=false;bt_pins_locked();}       /* Bluetooth is off: the chip goes off too */
 bt_kick_locked();IOLockUnlock(btLock);
}
static void fm_stop(void){
 uint32_t status=0;
 (void)fm_audio(true);(void)ios6leo_audio_fm_aux(0,&status);(void)ios6leo_audio_fm(0,0);
 (void)fm_set2(R_MASK,0);const int r=fm_set1(R_SYS,0);
 fm_let_go();fmAuxRun=0;fmStereo=0;fmRssi=0;fm_rds_clear(&fmRds);fm_publish_rds();
 IOLog("leo-fm: off, r=%d\n",r);fm_state(FM_OFF);
}
/* Chip under power with its patch, at most 20 s (the patch load takes some of it). */
static bool fm_chip(void){
 const uint64_t start=now();
 while(now()-start<20000000000ULL&&fm_wanted()){
  IOLockLock(btLock);const uint64_t t=now();
  if(!fmHold){fmHold=true;bt_kick_locked();}
  fm_force_locked(t);const bool ready=fm_chip_ready_locked(t);
  IOLockUnlock(btLock);
  if(ready)return true;
  IOSleep(20);
 }
 return false;
}
static bool fm_begin(void){
 fmError=0;fm_state(FM_STARTING);
 const uint64_t start=now();
 int r=fm_chip()?fm_setup():-1;
 if(!r)r=fm_tune(fmKhz);
 if(r){if(fm_wanted()){fmError=FM_E_CHIP;IOLog("leo-fm: chip does not start, r=%d\n",r);}return false;}
 fm_state(FM_STARTING);
 r=ios6leo_audio_fm(1,fmWantSpeaker);
 const uint64_t sound=now();
 while(!fm_sound()&&now()-sound<8000000000ULL&&fm_wanted())IOSleep(20);
 if(!fmAuxRun&&fm_wanted()){fmError=FM_E_SOUND;IOLog("leo-fm: sound path not open, r=%d\n",r);}
 IOLog("leo-fm: on, %u kHz, chip revision %x, %u ms\n",(unsigned)fmKhz,(unsigned)fmRevision,(unsigned)((now()-start)/1000000ULL));
 fm_state(FM_ON);return true;
}
static void fm_dump(void){
 static const uint8_t from[]={0x00,0x04,0x08,0x0c,0x10,0x14,0x28,0x4d,0xf8,0xfc};
 for(unsigned i=0;i<sizeof(from);i++){                 /* not the flags: reading clears them */
  uint8_t b[4];unsigned n=0;const int r=fm_get(from[i],from[i]==0x10U?2:4,b,&n);
  IOLog("leo-fm: %02x r=%d n=%u:%08x\n",from[i],r,n,n>=4U?(unsigned)(b[0]<<24|b[1]<<16|b[2]<<8|b[3]):n?(unsigned)(b[0]<<8|(n>1U?b[1]:0)):0U);
 }
}
/* Twice a second or so: RDS, signal, and whether somebody has reset the chip. false: set it up again. */
static bool fm_look(bool slow){
 uint8_t f[2]={0,0},b[FM_RDS_MOST];unsigned n=0;
 if(fm_get(R_FLAG,2,f,&n))return false;
 if(n>1U&&(f[1]&2U)&&!fm_get(R_RDS,FM_RDS_MOST,b,&n)){fmRdsReads++;(void)fm_rds_fifo(&fmRds,b,n);(void)fm_set2(R_MASK,0x0200);fm_publish_rds();}
 if(slow){
  if(fm_get(R_SYS,1,b)||!(b[0]&1U))return false;
  if(!fm_get(R_FMRSSI,1,b))fmRssi=(int)(int8_t)b[0];
 }
 return true;
}
static void fm_sleep(unsigned ms){
 AbsoluteTime deadline;clock_interval_to_deadline(ms,kMillisecondScale,&deadline);
 IOLockLock(fmLock);if(!fmKick)(void)IOLockSleepDeadline(fmLock,&fmKick,deadline,THREAD_UNINT);fmKick=false;IOLockUnlock(fmLock);
}
static void fm_thread(void *,wait_result_t){
 unsigned failed=0,round=0;bool on=false;uint64_t noPlug=0;
 for(;;){
  IOLockLock(fmLock);
  while(!fmWant&&!on){fmKick=false;(void)IOLockSleep(fmLock,&fmKick,THREAD_UNINT);}
  const bool want=fmWant,dump=fmWantDump;const uint32_t khz=fmWantKhz;const unsigned seek=fmWantSeek;const int pid=fmPid;
  if(on||!want){fmWantKhz=0;fmWantSeek=0;fmWantDump=false;}
  else if(khz){fmKhz=khz;fmWantKhz=0;}
  IOLockUnlock(fmLock);
  if(!want){fm_stop();on=false;failed=0;continue;}
  if(!on){
   on=fm_begin();
   if(on){failed=0;noPlug=0;}
   else if(!fm_wanted()||++failed>=(unsigned)FM_TRIES){
    const uint32_t error=fmError;IOLockLock(fmLock);fmWant=false;IOLockUnlock(fmLock);
    fm_stop();fmError=error;fm_publish();failed=0;
   }else{fm_let_go();fm_sleep(1500);}
   continue;
  }
  bool good=true;
  if(pid){struct proc *p=proc_find(pid);if(p)(void)proc_rele(p);else{IOLog("leo-fm: the app is gone\n");IOLockLock(fmLock);fmWant=false;IOLockUnlock(fmLock);continue;}}
  IOLockLock(btLock);const bool same=fmGen==btGen&&btPower&&btResetN;IOLockUnlock(btLock);
  if(!same)good=false;
  else if(khz)good=fm_tune(khz)>=0;
  else if(seek)good=fm_seek(seek==1U)>=0;
  if(good&&dump)fm_dump();
  if(good){
   (void)ios6leo_audio_fm(1,fmWantSpeaker);
   const bool path=fm_sound();
   if(fmJack)noPlug=0;else if(!noPlug)noPlug=now();else if(now()-noPlug>=FM_NO_PLUG_S*1000000000ULL){IOLog("leo-fm: no headphones for 10 minutes\n");IOLockLock(fmLock);fmWant=false;IOLockUnlock(fmLock);continue;}
   good=!fm_audio(!path||!fmJack||fmWantMute)&&!fm_mode();
   if(good&&++round%3U==0U)good=fm_look(round%12U==0U);
  }
  if(!good&&fm_wanted()){                          /* Bluetooth restarted the chip, or it did not answer */
   fm_state(FM_STARTING);IOLog("leo-fm: setting the receiver up again\n");
   if(!fm_chip()||fm_setup()||fm_tune(fmKhz)){if(fm_wanted()&&++failed>=(unsigned)FM_TRIES){IOLockLock(fmLock);fmWant=false;IOLockUnlock(fmLock);fm_stop();on=false;failed=0;fmError=FM_E_CHIP;fm_publish();}else fm_sleep(1000);continue;}
   failed=0;
  }
  fm_publish();
  fm_sleep(200);
 }
}

/* ---- users ---- */
static void fm_wake_locked(void){fmKick=true;IOLockWakeup(fmLock,&fmKick,true);}
static void fm_wish(int on,uint32_t khz,unsigned seek,int pid){
 IOLockLock(fmLock);
 if(khz)fmWantKhz=fm_in_band(khz);
 if(seek)fmWantSeek=seek;
 if(on>=0){fmWant=on!=0;fmPid=on?pid:0;fmSets++;if(on)fmError=0;}
 fm_wake_locked();IOLockUnlock(fmLock);
}
class IOS6LeoFM : public IOService {
 OSDeclareDefaultStructors(IOS6LeoFM)
public:
 virtual IOReturn setProperties(OSObject *properties);
};
OSDefineMetaClassAndStructors(IOS6LeoFM,IOService)
IOReturn IOS6LeoFM::setProperties(OSObject *properties){
 OSDictionary *d=OSDynamicCast(OSDictionary,properties);if(!d||!fmLock)return kIOReturnBadArgument;
 static const char *const names[]={"on","khz","seek","speaker","mute","us","look","mono"};int v[8];unsigned known=0;
 for(unsigned i=0;i<8U;i++){OSNumber *n=OSDynamicCast(OSNumber,d->getObject(names[i]));v[i]=n?(int)n->unsigned32BitValue():-1;if(n)known++;}
 if(!known||v[0]>1||(v[1]>=0&&(v[1]<FM_LOW||v[1]>FM_HIGH))||v[2]==0||v[2]>2)return kIOReturnBadArgument;
 IOLockLock(fmLock);
 if(v[3]>=0)fmWantSpeaker=v[3]!=0;
 if(v[4]>=0)fmWantMute=v[4]!=0;
 if(v[5]>=0)fmWantUs=v[5]!=0;
 if(v[7]>=0)fmWantMono=v[7]!=0;
 IOLockUnlock(fmLock);
 if(v[6]>=0&&fmState==(uint32_t)FM_OFF)(void)ios6leo_check_jack();
 if(known>(v[6]>=0?1U:0U))fm_wish(v[0],v[1]>0?(uint32_t)v[1]:0U,v[2]>0?(unsigned)v[2]:0U,proc_selfpid());
 fm_publish();
 return kIOReturnSuccess;
}

/* ---- debug monitor `fm` ---- */
static unsigned fm_number(const char *p,int *v){unsigned n=0;*v=0;while(*p==' ')p++;while(*p>='0'&&*p<='9'&&n<7U){*v=*v*10+(*p++-'0');n++;}return n;}
extern "C" void ios6leo_fm_command(const char *rest,void (*emit)(const char *)){
 char t[250];int v=0;while(*rest==' ')rest++;
 const char c=*rest;const unsigned digits=c?fm_number(rest+1+(rest[0]=='o'?(rest[1]=='n'?1:rest[1]=='f'?2:0):0),&v):0;
 if(c=='d'){ios6leo_audio_fm_mailbox(t,sizeof(t));emit(t);return;}   /* only reads */
 if(!fmLock){emit("fm: not registered (leo_fm=1 and leo_bt=1 enable it; sound also needs leo_fm_aux=1)\n");return;}
 if(c=='o'){if(rest[1]=='n')fm_wish(1,digits?(uint32_t)v*100U:0U,0,0);else fm_wish(0,0,0,0);}
 else if(c=='t'&&digits)fm_wish(-1,(uint32_t)v*100U,0,0);
 else if(c=='u'||c=='w')fm_wish(-1,0,c=='u'?1U:2U,0);
 else if(c=='v'){IOLockLock(fmLock);fmWantVolume=digits?v:-1;fm_wake_locked();IOLockUnlock(fmLock);}
 else if(c=='x'){IOLockLock(fmLock);fmWantSpeaker=v!=0;fm_wake_locked();IOLockUnlock(fmLock);}
 else if(c=='a'){IOLockLock(fmLock);fmAnyJack=v!=0;fm_wake_locked();IOLockUnlock(fmLock);}
 else if(c=='l'&&digits){IOLockLock(fmLock);fmLimit=(uint8_t)(v&0x7f);IOLockUnlock(fmLock);}
 else if(c=='q'){IOLockLock(fmLock);fmWantDump=true;fm_wake_locked();IOLockUnlock(fmLock);}
 else if(c&&c!='s'){emit("fm s|d state, mailbox (read) | on [MHz x 10] | off | t 1015 | u | w seek | v 0-255 | x 0|1 speaker | a 1 without plug | l N limit | q registers\n");return;}
 uint32_t s[6];ios6leo_audio_fm_state(s);
 snprintf(t,sizeof(t),"fm: state=%u error=%u khz=%u rssi=%d stereo=%u jack=%u run=%u gain=%u engine=%u volume=%d audio=%x aux=%x\n",(unsigned)fmState,(unsigned)fmError,(unsigned)fmKhz,
  fmRssi,(unsigned)fmStereo,(unsigned)s[1],(unsigned)s[0],(unsigned)s[2],(unsigned)s[3],fmVolumeNow,(unsigned)fmAudNow,(unsigned)fmAuxStatus);emit(t);
 char ps[9];for(unsigned i=0;i<8U;i++)ps[i]=fmRds.ps[i]<0x7fU?(char)fmRds.ps[i]:'?';
 ps[8]=0;
 snprintf(t,sizeof(t),"fm: rev=%x calls=%u late=%u setups=%u hold=%u force=%u limit=%u rds reads=%u groups=%u bad=%u pi=%04x name=\"%s\"\n",(unsigned)fmRevision,(unsigned)fmCalls,(unsigned)fmLate,(unsigned)fmSetups,
  fmHold?1U:0U,fmForce?1U:0U,fmLimit,(unsigned)fmRdsReads,(unsigned)fmRds.groups,(unsigned)fmRds.bad,fmRds.pi,ps);emit(t);
}
static void fm_register(IOService *platform){
 int enabled=0;thread_t thread;(void)PE_parse_boot_argn("leo_fm",&enabled,sizeof(enabled));
 if(enabled<=0||fmLock)return;
 IOLock *lock=IOLockAlloc();if(!lock)return;
 fm_rds_clear(&fmRds);
 fmLock=lock;
 if(kernel_thread_start_priority(fm_thread,0,IOS6_LEO_BACKGROUND_THREAD_PRIORITY,&thread)!=KERN_SUCCESS){fmLock=0;IOLockFree(lock);IOLog("leo-fm: no thread\n");return;}
 thread_deallocate(thread);fmOn=true;
 IOS6LeoFM *s=new IOS6LeoFM;
 if(s&&s->init()){s->setName("leo-fm");if(s->attach(platform)){fmService=s;fm_publish();fm_publish_rds();s->registerService();IOLog("leo-fm: service published, radio off\n");return;}}
 if(s)s->release();
}
