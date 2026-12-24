/* ---- capture beside playback: only with leo_mic ----
 * leo_mic=1: the serial command only; reads by iOS are counted, not served.
 * leo_mic=8000 or 16000: iOS gets the microphone too, opened at that rate.
 * No second thread: the playback engine calls cap_step() once per round, and
 * each call does one step of the opening or closing (at most one or two DSP
 * calls), so the queued playback (93 ms) does not run dry. The microphone is
 * only powered while the client counts its reads up in word MIC_CLIENT, or for
 * the serial command. Order of the steps as in record(); the codec is already
 * open for playback (Linux counts its users), so it is neither opened nor
 * closed here. The samples go as 48000 Hz mono into a ring behind the playback
 * ring. UNTESTED on the phone. */
enum{CAP_BUFFERS=4,CAP_DMA_BYTES=4096+CAP_BUFFERS*MIC_BUFFER,CAP_FRAMES=MIC_BUFFER/2,CAP_IDLE_MS=1000,
     CAP_OFF=0,CAP_BIAS,CAP_PATH,CAP_DIGITAL,CAP_ANALOG,CAP_ACDB,CAP_PREPARE,CAP_STANDBY,CAP_COMMIT,CAP_ATTACH,CAP_OPEN,CAP_WAIT,CAP_RUN,
     CAP_CLOSE,CAP_UNBIAS,CAP_ANALOG_OFF,CAP_DIGITAL_OFF,CAP_DETACH};
/* windowed sinc, six phases of 16 taps, Q14 (work/mic/tools/fir.py) */
static const int16_t capFir[96]={
 -6,-2,6,18,31,40,41,28,0,-40,-84,-120,-135,-116,-59,34,
 146,251,319,320,238,71,-157,-400,-599,-691,-628,-391,0,479,944,1276,
 1361,1122,544,-307,-1288,-2190,-2774,-2810,-2129,-659,1543,4294,7297,10187,12592,14181,
 14740,14181,12592,10189,7297,4294,1543,-659,-2129,-2810,-2774,-2190,-1288,-307,544,1122,
 1361,1276,944,479,0,-391,-628,-691,-599,-400,-157,71,238,320,319,251,
 146,34,-59,-116,-135,-120,-84,-40,0,28,41,40,31,18,6,-2};
static IOBufferMemoryDescriptor *capMemory;static uint8_t *capVA;static uint32_t capPA;
static uint32_t micMode,micRate;        /* leo_mic; the rate the stream is opened with */
static uint32_t capStep,capQueued,capTaken,capUp,capEnd,capSeen,capOpens,capUntouched;
static bool capRated,capClock,capBias,capPath,capAttached,capOpened,capDead;static volatile bool capTest;
static int capError;static uint32_t capStatus,capFailedAt;
static uint64_t capReadAt,capMark,capHost;static uint32_t capMs;
static int capPast[16];
static int capLow,capHigh;static uint32_t capSum,capFrames,capBase,capReal;

static bool cap_ready(void){return micMode&&engShared;}
static bool cap_memory(void)
{
 if(capVA)return true;
 IOOptionBits options=kIODirectionInOut|kIOMemoryPhysicallyContiguous|kIOMemoryMapperNone|kIOMapInhibitCache;
 IOBufferMemoryDescriptor *m=IOBufferMemoryDescriptor::withOptions(options,CAP_DMA_BYTES,4096);
 uint8_t *va=m?(uint8_t *)m->getBytesNoCopy():0;uint32_t covered=0;uint64_t base=0;
 while(va&&covered<(uint32_t)CAP_DMA_BYTES){
  IOByteCount length=0;uint64_t physical=m->getPhysicalSegment(covered,&length,kIOMemoryMapperNone);
  if(!covered)base=physical;
  if(!length||!physical||physical!=base+covered||(base&4095U)||base>0xffffffffULL-CAP_DMA_BYTES)break;
  covered+=(uint32_t)length;
 }
 if(!va||covered<(uint32_t)CAP_DMA_BYTES){ALOG("mic: no DMA memory");if(m)m->release();return false;}
 flush_dcache((vm_offset_t)va,CAP_DMA_BYTES,0);
 for(unsigned i=0;i<(unsigned)CAP_DMA_BYTES;i++)va[i]=0;
 capMemory=m;capVA=va;capPA=(uint32_t)base;
 return true;
}
static void cap_publish(void)
{
 if(!engHeader)return;
 engHeader[LEO_AUDIO_SHM_MIC_ERROR]=(uint32_t)capError;
 fence();
 engHeader[LEO_AUDIO_SHM_MIC_STATE]=capStep==CAP_RUN?LEO_AUDIO_STATE_RUNNING:capError?LEO_AUDIO_STATE_ERROR:capStep?LEO_AUDIO_STATE_STARTING:LEO_AUDIO_STATE_IDLE;
}
static void cap_fail(int error,int status)
{
 capError=error;capStatus=(uint32_t)status;capFailedAt=capStep;
 /* No answer at all: the playback run ends too and connects again. Not twice. */
 if(dspLost)capDead=true;
 ALOG("mic: step %u failed error=%d status=%x%s",capStep,error,(uint32_t)status,capDead?"; off until the next boot":"");
 capStep=CAP_CLOSE;
}
static bool cap_want(void)
{
 uint32_t count=engHeader[LEO_AUDIO_SHM_MIC_CLIENT];
 if(count!=capSeen){capSeen=count;capReadAt=now_ns();}
 if(capReadAt&&now_ns()-capReadAt>=(uint64_t)CAP_IDLE_MS*MS)capReadAt=0;
 return capTest||(micMode>1U&&capReadAt);
}
static void cap_buffer(uint32_t slot)
{
 uint8_t *pcm=capVA+4096+slot*MIC_BUFFER;bool untouched=true;
 int16_t *ring=(int16_t *)((uint8_t *)engHeader+LEO_AUDIO_SHM_BYTES);const uint32_t step=6U/capUp;
 fence();
 for(unsigned i=0;i<(unsigned)CAP_FRAMES;i++){
  int v=(int16_t)((uint16_t)pcm[2U*i]|(uint16_t)pcm[2U*i+1U]<<8);
  if(v!=(int16_t)MIC_FILL)untouched=false;
  if(v<capLow)capLow=v;
  if(v>capHigh)capHigh=v;
  capSum+=(uint32_t)(v<0?-v:v);
  for(unsigned t=15;t;t--)capPast[t]=capPast[t-1U];
  capPast[0]=v;
  if(capUp==1U){ring[capEnd++&(LEO_AUDIO_MIC_FRAMES-1U)]=(int16_t)v;continue;}
  for(uint32_t k=0;k<capUp;k++){
   int a=8192;const int16_t *h=capFir+k*step;
   for(unsigned t=0;t<16U;t++)a+=capPast[t]*h[t*6U];
   a>>=14;if(a>32767)a=32767;if(a<-32768)a=-32768;
   ring[capEnd++&(LEO_AUDIO_MIC_FRAMES-1U)]=(int16_t)a;
  }
 }
 for(unsigned i=0;i<(unsigned)MIC_BUFFER;i+=2){pcm[i]=(uint8_t)MIC_FILL;pcm[i+1U]=(uint8_t)(MIC_FILL>>8);}
 fence();
 if(untouched)capUntouched++;
 capFrames+=CAP_FRAMES;
 engHeader[LEO_AUDIO_SHM_MIC_END]=capEnd;
}
/* The rate the DSP really delivers: it played a 44100 stream at 48000. */
static void cap_rate(void)
{
 uint32_t s=0,us=span_us(capHost,mach_absolute_time(),&s),ms=s*1000U+us/1000U,n=(capTaken-capBase)*(uint32_t)CAP_FRAMES;
 if(!ms||ms>4000000U)return;
 capMs=ms;capReal=n/ms*1000U+n%ms*1000U/ms;
 if(capRated||capTaken-capBase<6U)return;
 capRated=true;
 uint32_t up=capReal>28000U?1U:capReal>11300U?3U:6U;
 if(up!=capUp){ALOG("mic: opened as %u Hz, delivers about %u Hz",micRate,capReal);capUp=up;}
}
static void cap_step(void)
{
 if(!micMode||!engHeader)return;
 bool want=cap_want();int r=0;
 if(!want&&!capStep)capError=0;
 if(capStep==CAP_OFF){
  if(!want||capDead||capError)return;
  capOpens++;capRated=capClock=capBias=capPath=capAttached=capOpened=false;
  capQueued=capTaken=capReal=0;capUp=48000U/micRate;for(unsigned i=0;i<16U;i++)capPast[i]=0;
  capStep=CAP_BIAS;
  if(!cap_memory())cap_fail(LEO_AUDIO_E_MAP,0);
 }else if(!want&&capStep<CAP_CLOSE)capStep=CAP_CLOSE;
 const uint32_t now=capStep;
 switch(now){
 case CAP_BIAS:
  if(clock_call(PCOM_CLK_REGIME_SEC_SEL_SPEED,52,micRate>8000U?4:1)||clock_call(PCOM_CLK_REGIME_SEC_ENABLE,52,0)){cap_fail(LEO_AUDIO_E_CLOCK,0);break;}
  capClock=true;capBias=true;mic_bias(true,false);capMark=now_ns();capStep++;break;
 case CAP_PATH: /* the supply settles for 60 ms, htcleo_mic_enable() */
  if(now_ns()-capMark<60ULL*MS)break;
  capPath=true;
  r=dal_f1(&dAdie,ADIE_OP_SET_PATH,ADIE_PATH_HANDSET_TX,1);
  if(!r)r=dal_f1(&dAdie,ADIE_OP_SET_FREQ_PLAN,1,micRate>8000U?48000:8000);
  if(r)cap_fail(LEO_AUDIO_E_CODEC,r);else capStep++;
  break;
 case CAP_DIGITAL:case CAP_ANALOG:
  if((r=dal_f1(&dAdie,ADIE_OP_PROCEED,1,now==CAP_DIGITAL?0x0100:0x1000)))cap_fail(LEO_AUDIO_E_CODEC,r);else capStep++;
  break;
 case CAP_ACDB:acdb_update(507,micRate,DEVICE_HANDSET_MIC,micRate);capStep++;break;
 case CAP_PREPARE:case CAP_STANDBY:case CAP_COMMIT:{
  uint32_t change[5]={0,0,DEVICE_HANDSET_MIC,DEVICE_HANDSET_MIC,0x100U};
  r=now==CAP_PREPARE?audio_ioctl(&sControl,IOCTL_SWITCH_PREPARE,change,18):audio_ioctl(&sControl,now==CAP_STANDBY?IOCTL_SWITCH_STANDBY:IOCTL_SWITCH_COMMIT,0,0);
  if(r)cap_fail(LEO_AUDIO_E_ROUTE,r);else capStep++;
  break;}
 case CAP_ATTACH:{
  uint32_t unmute[5]={0,0,DEVICE_HANDSET_MIC,1,0};
  if((r=audio_ioctl(&sControl,IOCTL_SET_DEVICE_MUTE,unmute,20)))ALOG("mic: unmute status=%d",r);
  if(!session_begin(&sCapture,3)){cap_fail(LEO_AUDIO_E_ATTACH,(int)last[1]);break;}
  capAttached=true;capStep++;break;}
 case CAP_OPEN:{
  uint8_t *f=capVA;f[0]=1;f[2]=16;put32(f+4,micRate);f[8]=1;f[9]=1;
  for(unsigned i=0;i<(unsigned)(CAP_BUFFERS*MIC_BUFFER);i+=2){f[4096U+i]=(uint8_t)MIC_FILL;f[4097U+i]=(uint8_t)(MIC_FILL>>8);}
  fence();
  uint32_t request[20];for(unsigned i=0;i<20;i++)request[i]=0;
  request[2]=1;request[3]=1;request[4]=DEVICE_DEFAULT;request[8]=0x20; /* OPEN_READ, CONTEXT_RECORD */
  request[9]=FORMAT_PCM;request[10]=capPA;request[11]=10;request[12]=MIC_BUFFER;
  if((r=dal_f5(&sCapture.dal,AUDIO_OP_OPEN,request,80))){cap_fail(LEO_AUDIO_E_OPEN,r);break;}
  capMark=now_ns();capStep++;break;}
 case CAP_WAIT:
  service();
  if(!sCapture.openDone){if(now_ns()-capMark>=3000ULL*MS)cap_fail(LEO_AUDIO_E_OPEN,-2);break;}
  if(sCapture.openStatus){cap_fail(LEO_AUDIO_E_OPEN,(int)sCapture.openStatus);break;}
  capOpened=true;
  if((r=audio_ioctl(&sCapture,IOCTL_SESSION_START,0,0))){cap_fail(LEO_AUDIO_E_START,r);break;}
  capMark=now_ns();capStep++;break;
 case CAP_RUN:{
  uint32_t done=sCapture.bufDone;
  if(done!=capTaken&&done-capTaken<=capQueued-capTaken){
   if(!capTaken){capHost=mach_absolute_time();capBase=done;}
   while(capTaken!=done){cap_buffer(capTaken%CAP_BUFFERS);capTaken++;}
   capMark=now_ns();if(capTaken!=capBase)cap_rate();
  }else if(now_ns()-capMark>=2000ULL*MS){cap_fail(LEO_AUDIO_E_READ,-2);break;}
  /* all four at the start, then what came back */
  while(capQueued-capTaken<(uint32_t)CAP_BUFFERS){
   uint32_t at=capQueued%CAP_BUFFERS;
   uint32_t buffer[13]={sCapture.session,at+1U,capPA+4096U+at*MIC_BUFFER,MIC_BUFFER,1,0,0x0cU,0,0,0,0,0,0};
   if((r=dal_f5(&sCapture.dal,AUDIO_OP_READ,buffer,52))<0)break;
   if(r)ALOG("mic: READ status=%d",r);
   capQueued++;
  }
  if(r<0)cap_fail(LEO_AUDIO_E_READ,r);
  break;}
 case CAP_CLOSE:
  if(capOpened){(void)audio_ioctl(&sCapture,IOCTL_STREAM_STOP,0,0);(void)dal_f0(&sCapture.dal,AUDIO_OP_CLOSE,sCapture.session);}
  capStep++;break;
 case CAP_UNBIAS:if(capBias)mic_bias(false);capStep++;break;
 case CAP_ANALOG_OFF:if(capPath)(void)dal_f1(&dAdie,ADIE_OP_PROCEED,1,0x0750);capStep++;break;
 case CAP_DIGITAL_OFF:if(capPath)(void)dal_f1(&dAdie,ADIE_OP_PROCEED,1,0x0600);capStep++;break;
 default:
  if(capAttached)session_end(&sCapture);
  if(capClock)(void)clock_call(PCOM_CLK_REGIME_SEC_DISABLE,52,0);
  capStep=CAP_OFF;
  ALOG("mic: closed error=%d buffers=%u real rate=%u",capError,capTaken,capReal);
 }
 cap_publish();
}
/* The playback run ends: the microphone goes first, its codec path needs dAdie open. */
static void cap_finish(void)
{
 if(!capStep)return;
 if(capStep<CAP_CLOSE)capStep=CAP_CLOSE;
 while(capStep)cap_step();
}
static void eng_thread(void *,wait_result_t);
/* engineLock held. Runs the engine for the command alone, playing silence. */
static bool cap_engine(void)
{
 thread_t thread;
 engHeader[LEO_AUDIO_SHM_WRITE_END]=0; /* not the last run's sound */
 engAlive=true;engError=0;engState=LEO_AUDIO_STATE_STARTING;
 if(kernel_thread_start_priority(eng_thread,0,ENG_PRIORITY,&thread)!=KERN_SUCCESS){engAlive=false;engState=LEO_AUDIO_STATE_IDLE;return false;}
 thread_deallocate(thread);
 return true;
}
/* The serial command with leo_mic: through the engine, so it also works while
 * something plays. rate 0 = the one of leo_mic. Gives numbers only. */
static int cap_test(unsigned ms,uint32_t rate,uint32_t out[8])
{
 int result=0;uint32_t normal=0,target=0;
 IOLockLock(engineLock);
 if(!engShared||capTest)result=LEO_AUDIO_E_BUSY;
 else if(engState==LEO_AUDIO_STATE_ERROR&&now_ns()-engErrorAt<5000ULL*MS)result=LEO_AUDIO_E_BUSY;
 else if(capDead)result=LEO_AUDIO_E_READ;
 else{
  normal=micRate;if(rate&&!capStep)micRate=rate;
  target=ms*(micRate/1000U);capError=0;capStatus=capFailedAt=0;capUntouched=0;
  capLow=32767;capHigh=-32768;capSum=0;capFrames=0;capTest=true;
  if(engState==LEO_AUDIO_STATE_ERROR)engState=LEO_AUDIO_STATE_IDLE;
 }
 IOLockUnlock(engineLock);
 if(result)return result;
 uint64_t start=now_ns();
 while(!result&&capFrames<target){
  IOLockLock(engineLock);
  if(capError)result=capError;
  else if(engState==LEO_AUDIO_STATE_ERROR)result=engError?engError:LEO_AUDIO_E_START;
  else if(now_ns()-start>=(uint64_t)(ms+15000U)*MS)result=LEO_AUDIO_E_READ;
  else if(!engAlive&&!cap_engine())result=LEO_AUDIO_E_MAP;
  IOLockUnlock(engineLock);
  IOSleep(10);
 }
 uint32_t frames=capFrames;
 out[0]=capFailedAt?capFailedAt:capStep;out[1]=capStatus;out[2]=frames/CAP_FRAMES;out[3]=frames;
 out[4]=frames?(uint32_t)capLow:0U;out[5]=frames?(uint32_t)capHigh:0U;out[6]=frames?capSum/frames:0U;
 out[7]=last[2]|(capUntouched?(uint32_t)LEO_AUDIO_F_MIC_UNTOUCHED:0U);
 capTest=false;start=now_ns();
 while(capStep&&!capReadAt&&now_ns()-start<5000ULL*MS)IOSleep(10);
 IOLockLock(engineLock);micRate=normal;IOLockUnlock(engineLock);
 ALOG("mic %u ms result=%d step=%u status=%x frames=%u low=%d high=%d mean=%u",ms,result,out[0],out[1],frames,(int)out[4],(int)out[5],out[6]);
 return result;
}
/* out[0]=leo_mic, [1]=step now, [2]=last error, [3]=times opened, [4]=frames/s
 * the DSP delivered, [5]=measured over ms, [6]=reads by iOS, [7]=buffers in this run */
extern "C" void ios6leo_audio_mic_state(uint32_t out[8])
{
 out[0]=micMode;out[1]=capStep;out[2]=(uint32_t)capError;out[3]=capOpens;out[4]=capReal;out[5]=capMs;
 out[6]=engHeader?engHeader[LEO_AUDIO_SHM_MIC_CLIENT]:0U;out[7]=capTaken;
}

