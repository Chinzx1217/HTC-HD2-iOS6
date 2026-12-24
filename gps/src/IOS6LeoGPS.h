/* GPS of the HD2 for iOS, included in IOS6LeoAudio.cpp behind IOS6LeoModem.h, whose
 * RPC router, pdsm calls and NMEA reader it uses. Exists only with the boot argument
 *   leo_gps=1   device /dev/cu.leogps for Apple's locationd, and the serial command `gps`
 *   leo_gps=2   only the serial command, nothing for iOS
 *
 * locationd opens the device when its setting NmeaDeviceName names it, and reads it with
 * its own CLNmeaLocationProvider. The receiver is on while the device is open (or for the
 * time asked for on the serial line) and off otherwise. How long locationd keeps it open is
 * its own setting AutoShutdownDelay: seconds after the last program stopped asking.
 *
 * What goes to locationd: a pair of RMC + GGA lines, only for a fix the receiver itself
 * calls valid (GGA quality 1 or 2, RMC status A, same second) with a horizontal dilution of
 * at most 3.0. No fix = nothing sent; locationd then says itself that it knows no place.
 * Its accuracy is a fixed setting (NmeaHorizontalAccuracy, should be 30 = 3.0 x 10 m).
 *
 * Never done here: radio on (AT+CFUN), any AT command, NV access, network-assisted fixes.
 * Coordinates are never printed. */
extern "C" bool ios6leo_gps_node_make(void);                  /* IOS6LeoGPSNode.h, in IOS6LeoBluetooth.cpp */
extern "C" bool ios6leo_gps_node_feed(const char *text,unsigned n);
enum{GPS_HDOP10_MAX=30,GPS_SETTLE_MS=1500,GPS_SEARCH_S=600,GPS_REST_S=120,GPS_NO_FIX=1000};
enum{GPS_OFF,GPS_STARTING,GPS_SEARCHING,GPS_FIX,GPS_RESTING,GPS_FAILED};
static int gpsMode;                                             /* leo_gps */
static IOLock *gpsLock;
static bool gpsNode,gpsHold;                                    /* device open; `gps off` */
static volatile UInt32 gpsBusy;                                 /* the serial line reads gpsSat/gpsOut: single words only */
static uint64_t gpsManualUntil;
static void (*gpsEmit)(const char *);
static struct{int state,error;unsigned starts,sent,held,full,seconds;}gpsNow;
struct GPSPair{char gga[88],rmc[88],ggaTime[12],rmcTime[12];};
static GPSPair gpsPair;
struct GPSSat{uint8_t id,db;};
static GPSSat gpsSat[32];static unsigned gpsSats,gpsSatsNew;static GPSSat gpsSatNew[32];

static void gps_register(void)
{
 (void)PE_parse_boot_argn("leo_gps",&gpsMode,sizeof(gpsMode));
 if(gpsLock||(gpsMode!=1&&gpsMode!=2))return;
 if(!audioLock)audioLock=IOLockAlloc();
 if(audioLock&&!rpcLock)rpcLock=IORecursiveLockAlloc();
 if(rpcLock)gpsLock=IOLockAlloc();
}

/* ---- sentences ---- */
/* Copies field n when it is made of digits, one point and a sign at most. False: empty or something else. */
static bool gps_number(const char *s,unsigned n,char *out,unsigned cap)
{
 const char *p=field(s,n);unsigned i=0,points=0,digits=0;
 if(*p=='-')out[i++]=*p++;
 for(;*p&&*p!=','&&i<cap-1U;p++){
  if(*p=='.'){if(points++)break;}else if(*p<'0'||*p>'9')break;else digits++;
  out[i++]=*p;
 }
 out[i]=0;
 if((*p&&*p!=',')||!digits){out[0]=0;return false;}
 return true;
}
static char gps_letter(const char *s,unsigned n,char a,char b)
{
 const char *p=field(s,n);return (p[0]==a||p[0]==b)&&(!p[1]||p[1]==',')?p[0]:0;
}
/* lat,N,lon,E from field n on, checked. */
static bool gps_place(const char *s,unsigned n,char *out,unsigned cap)
{
 char lat[16],lon[16],ns,ew;
 if(!gps_number(s,n,lat,sizeof(lat))||!gps_number(s,n+2U,lon,sizeof(lon)))return false;
 ns=gps_letter(s,n+1U,'N','S');ew=gps_letter(s,n+3U,'E','W');
 if(!ns||!ew||lat[0]=='-'||lon[0]=='-')return false;
 const char *p=lat;unsigned a=number(&p);p=lon;unsigned o=number(&p);
 if(a%100U>59U||o%100U>59U||a>9000U||o>18000U||(!nmea_angle(lat,'N')&&!nmea_angle(lon,'E')))return false;
 snprintf(out,cap,"%s,%c,%s,%c",lat,ns,lon,ew);
 return true;
}
static bool gps_same_time(const char *a,const char *b){return a[0]&&!strncmp(a,b,6);}
static unsigned gps_line(char *out,unsigned cap,const char *body)
{
 unsigned sum=0;for(const char *p=body;*p;p++)sum^=(uint8_t)*p;
 snprintf(out,cap,"$%s*%02X\r\n",body,sum);                     /* Apple compares with capital letters */
 return (unsigned)strlen(out);
}
static void gps_forward(void)
{
 if(!gps_same_time(gpsPair.ggaTime,gpsPair.rmcTime))return;
 char text[200];unsigned n=0;
 /* speed first: locationd reports the place when the GGA line comes and takes the speed along */
 if(gpsPair.rmc[0])n=gps_line(text,sizeof(text),gpsPair.rmc);
 n+=gps_line(text+n,sizeof(text)-n,gpsPair.gga);
 if(ios6leo_gps_node_feed(text,n))gpsNow.sent++;else gpsNow.full++;
 bzero(text,sizeof(text));bzero(&gpsPair,sizeof(gpsPair));
}
/* A line with the right checksum, without $ and *XX. The fields are taken over one by one,
 * so that locationd always gets the field count its parser insists on. */
static void gps_sentence(const char *s)
{
 char place[40],t[12],a[12],b[12],c[12];const char *p;
 if(strlen(s)<7U)return;
 if(!strncmp(s+2,"GGA,",4)){
  gpsPair.gga[0]=gpsPair.ggaTime[0]=0;
  if(!gps_number(s,1,t,sizeof(t))||strlen(t)<6U||!gps_letter(s,6,'1','2')||!gps_place(s,2,place,sizeof(place)))return;
  if(!fix.hdop10||fix.hdop10>GPS_HDOP10_MAX){gpsNow.held++;return;} /* nmea_line() has just read it from this line */
  if(!gps_number(s,9,a,sizeof(a)))return;                       /* 2D fixes carry one too */
  if(!gps_number(s,11,b,sizeof(b)))strlcpy(b,"0.0",sizeof(b));
  snprintf(gpsPair.gga,sizeof(gpsPair.gga),"GPGGA,%s,%s,%c,%02u,%u.%u,%s,M,%s,M,,",t,place,*field(s,6),fix.used%100U,fix.hdop10/10U,fix.hdop10%10U,a,b);
  strlcpy(gpsPair.ggaTime,t,sizeof(gpsPair.ggaTime));gps_forward();
 }else if(!strncmp(s+2,"RMC,",4)){
  gpsPair.rmc[0]=gpsPair.rmcTime[0]=0;
  if(!gps_letter(s,2,'A','A')||!gps_number(s,1,t,sizeof(t))||strlen(t)<6U)return;
  if(gps_place(s,3,place,sizeof(place))&&gps_number(s,7,a,sizeof(a))&&gps_number(s,8,b,sizeof(b))&&gps_number(s,9,c,sizeof(c))&&a[0]!='-'&&b[0]!='-')
   snprintf(gpsPair.rmc,sizeof(gpsPair.rmc),"GPRMC,%s,A,%s,%s,%s,%s,,,A",t,place,a,b,c);
  strlcpy(gpsPair.rmcTime,t,sizeof(gpsPair.rmcTime));gps_forward();
 }else if(!strncmp(s+2,"GSV,",4)){
  p=field(s,1);unsigned total=number(&p);p=field(s,2);unsigned index=number(&p);
  if(index==1U)gpsSatsNew=0;
  for(unsigned i=4;i<20U;i+=4U){
   p=field(s,i);unsigned id=number(&p);p=field(s,i+3U);unsigned db=number(&p);
   if(id&&id<256U&&db<100U&&gpsSatsNew<32U){gpsSatNew[gpsSatsNew].id=(uint8_t)id;gpsSatNew[gpsSatsNew++].db=(uint8_t)db;}
  }
  if(index==total){for(unsigned i=0;i<gpsSatsNew;i++)gpsSat[i]=gpsSatNew[i];gpsSats=gpsSatsNew;}
 }
}
static void gps_read(void)
{
 while(chan_pump(&chNmea)||chNmea.accLen){
  for(uint32_t i=0;i<chNmea.accLen;i++){
   unsigned had=fix.sentences;nmea_byte((char)chNmea.acc[i]);chNmea.acc[i]=0;
   if(fix.sentences!=had)gps_sentence(fix.line);
  }
  chNmea.accLen=0;
 }
}

/* ---- receiver ---- */
static bool gps_manual(void){return gpsManualUntil>now_ns();}
static bool gps_wanted(void){return gps_manual()||(gpsNode&&!gpsHold);}
/* Sleeps in small steps as long as the receiver is wanted for the same reason. */
static bool gps_wait_wanted(unsigned ms)
{
 bool manual=gps_manual();
 for(unsigned t=0;t<ms;t+=100U){if(!gps_wanted()||(!manual&&gps_manual()))return false;IOSleep(100);}
 return gps_wanted();
}
static void gps_forget(void){fix_clear();bzero(&gpsPair,sizeof(gpsPair));gpsSats=gpsSatsNew=0;}
/* Start, loop, stop. 0 = ended because nobody wants it any more, GPS_NO_FIX = searched long enough, other = failed. */
static int gps_session(void)
{
 uint64_t start=now_ns();
 while(!pdsmFound&&now_ns()-start<3000ULL*MS){gps_pump();IOSleep(5);}
 if(!pdsmFound)return -10;
 if(!chan_open(&chNmea,"GPSNMEA",0,1000))return -11;
 nmea_pump(false);gps_forget();gpsEvents=gpsCalls=gpsSky=0;gpsDone=false;
 uint32_t id=0,x=0,client=PDSM_CLIENT_PD;int e=gps_serve()?0:-1;
 if(!e)e=gps_call(2,&client,1,&id);
 if(e||(int)id<0)return e?e:-12;
 /* the calls of Android's libgps for a stand-alone fix every second, see modem_gps() */
 const uint32_t pd[6]={id,0,0,0,0xf3f0ffffU,0},pa[6]={id,0,2,0,0x07ffefe0U,0},ext[6]={id,0,1,0,4,0};
 const uint32_t get[29]={0,0,1,1,1,999999999U,1,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,0,1,50,2,id},end[4]={0,0,0,id};
 e=gps_call(4,pd,6,&x);if(!e)e=gps_call(5,pa,6,&x);if(!e)e=gps_call(8,ext,6,&x);if(!e)e=gps_call(9,&id,1,&x);
 bool session=false;
 if(!e){session=true;e=gps_call(11,get,29,&x);}
 uint64_t asked=now_ns(),lost=asked,told=asked;start=asked;gpsNow.state=GPS_SEARCHING;
 while(!e&&gps_wanted()&&!modemStop){
  gps_pump();gps_read();
  /* The modem has greeted anew: our calls are gone. Linux answers every HELLO, the sound driver only the first. */
  if(!gpsServer){(void)rr_control(RR_HELLO,0,0);e=-14;break;}
  uint64_t t=now_ns();bool good=(fix.quality==1U||fix.quality==2U)&&fix.valid;
  gpsNow.seconds=(unsigned)((t-start)/(1000ULL*MS));gpsNow.state=good?GPS_FIX:GPS_SEARCHING;
  if(good)lost=t;
  if(gps_manual()){if(t-told>=5000ULL*MS){told=t;gps_report(gpsNow.seconds);}}
  else if(t-lost>=(uint64_t)GPS_SEARCH_S*1000ULL*MS){e=GPS_NO_FIX;break;}
  if(gpsDone&&t-asked>=1000ULL*MS){gpsDone=false;asked=t;e=gps_call(11,get,29,&x);if(e)break;}
  IOSleep(20);
 }
 /* the receiver goes off on every way out */
 for(start=now_ns();!pdsmFound&&now_ns()-start<3000ULL*MS;){gps_pump();IOSleep(5);}
 int off=0;if(session)off=gps_call(12,end,4,&x);
 if(off)off=gps_call(12,end,4,&x);
 (void)gps_call(10,&id,1,&x);(void)gps_call(3,&id,1,&x);
 for(unsigned i=0;i<10;i++){gps_pump();IOSleep(20);}               /* answers to the last callbacks */
 nmea_pump(false);gps_forget();
 for(unsigned i=0;i<4;i++)bzero(modemRx[i].b,sizeof(modemRx[i].b));
 return e&&e!=GPS_NO_FIX?e:off?-20:e;
}
/* One turn of the worker, only called while the receiver is wanted. */
static void gps_round(void)
{
 if(!gps_manual()&&!gps_wait_wanted(GPS_SETTLE_MS))return;       /* opened and closed again at once */
 if(!OSCompareAndSwap(0,1,&modemBusy)){(void)gps_wait_wanted(1000);return;} /* `modem ...` is using the modem */
 gpsNow.state=GPS_STARTING;gpsNow.starts++;gpsNow.seconds=0;modemStop=false;modemEmit=gps_manual()?gpsEmit:0;
 bool manual=modemEmit!=0;
 int e=modem_bring_up(true)?gps_session():-13;
 gpsNow.error=e==GPS_NO_FIX?0:e;gpsNow.state=e==GPS_NO_FIX?GPS_RESTING:e?GPS_FAILED:GPS_OFF;
 if(manual){
  modem_say(e?"gps: receiver off, error %d\n":"gps: receiver off\n",e);
  if(e){IOLockLock(gpsLock);gpsManualUntil=0;IOLockUnlock(gpsLock);}
 }
 modemEmit=0;modemBusy=0;
 if(e)(void)gps_wait_wanted((e==GPS_NO_FIX?(unsigned)GPS_REST_S:30U)*1000U);
}
static void gps_thread(void *,wait_result_t)
{
 if(gpsMode==1){
  (void)IOService::waitForService(IOService::resourceMatching("IOBSD"));
  if(!ios6leo_gps_node_make())IOLog("leo-gps: no device node\n");
 }
 for(;;){
  IOLockLock(gpsLock);
  while(!gps_wanted()){gpsNow.state=GPS_OFF;(void)IOLockSleep(gpsLock,&gpsNode,THREAD_UNINT);}
  IOLockUnlock(gpsLock);
  gps_round();
 }
}
static void gps_start_worker(void)
{
 thread_t t=THREAD_NULL;
 if(gpsLock&&OSCompareAndSwap(0,1,&gpsBusy)){
  if(kernel_thread_start_priority(gps_thread,0,IOS6_LEO_BACKGROUND_THREAD_PRIORITY,&t)==KERN_SUCCESS)thread_deallocate(t);
  else IOLog("leo-gps: no worker thread\n");
 }
}
/* From the device: first open, last close. */
extern "C" void ios6leo_gps_node_open(bool open)
{
 if(!gpsLock)return;
 IOLockLock(gpsLock);gpsNode=open;IOLockWakeup(gpsLock,&gpsNode,false);IOLockUnlock(gpsLock);
}

/* gps | gps on [S] | gps sat | gps off | gps auto */
extern "C" void ios6leo_gps_command(const char *rest,void (*emit)(const char *))
{
 static const char *const state[6]={"off","starting","on, searching","on, position known","off, no fix found, waits before the next try","off, failed"};
 char t[200];const char *seconds;
 while(*rest==' ')rest++;
 if(!gpsLock){emit("gps: off (needs leo_gps=1)\n");return;}
 if((seconds=behind(rest,"on"))!=0){
  unsigned s=number(&seconds);if(!s)s=120;if(s<10U)s=10;if(s>900U)s=900;
  IOLockLock(gpsLock);gpsEmit=emit;gpsManualUntil=now_ns()+(uint64_t)s*1000ULL*MS;IOLockWakeup(gpsLock,&gpsNode,false);IOLockUnlock(gpsLock);
  snprintf(t,sizeof(t),"gps: receiver on for %u s; the first fix can take minutes under open sky\n",s);emit(t);return;
 }
 if(!strncmp(rest,"off",3)||!strncmp(rest,"auto",4)){
  IOLockLock(gpsLock);gpsManualUntil=0;gpsHold=rest[0]=='o';IOLockWakeup(gpsLock,&gpsNode,false);IOLockUnlock(gpsLock);
  emit(rest[0]=='o'?"gps: receiver goes off and stays off, also for apps, until `gps auto`\n":"gps: on while iOS uses the location\n");return;
 }
 if(!strncmp(rest,"sat",3)){
  unsigned n=gpsSats;
  snprintf(t,sizeof(t),"gps: satellites in view %u, used %u, hdop %u.%u\n",n,fix.used,fix.hdop10/10U,fix.hdop10%10U);emit(t);
  for(unsigned i=0;i<n&&i<32U;i++){
   snprintf(t,sizeof(t)," %3u  %2u dB  %.*s\n",gpsSat[i].id,gpsSat[i].db,(int)(gpsSat[i].db/2U),"##################################################");emit(t);
  }
  return;
 }
 if(*rest){emit("usage: gps | gps on [SECONDS] | gps sat | gps off | gps auto\n");return;}
 snprintf(t,sizeof(t),"gps: receiver %s; %u s, starts %u, error %d\n",state[gpsNow.state],gpsNow.seconds,gpsNow.starts,gpsNow.error);emit(t);
 snprintf(t,sizeof(t)," iOS: device %s%s; positions given %u, held back (hdop above %u.%u) %u, not taken %u\n",gpsMode==2?"not made (leo_gps=2)":gpsNode?"open":"closed",
          gpsHold?", switched off by `gps off`":"",gpsNow.sent,GPS_HDOP10_MAX/10U,GPS_HDOP10_MAX%10U,gpsNow.held,gpsNow.full);emit(t);
}
