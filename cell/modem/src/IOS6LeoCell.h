/* SIM, signal, operator and the data connection of the HD2 for iOS. Included in IOS6LeoAudio.cpp behind IOS6LeoModem.h, whose
 * shared memory, SMD channels and text helpers it uses. The border to the iOS side is leo_cell_abi.h, the PPP is leo_cell_ppp.h.
 *
 * Boot argument   leo_cell=0 or missing: nothing here runs, no thread, no memory
 *                 leo_cell=1: questions only (AT+CFUN? CPIN? CSQ CREG? CGREG? COPS? and AT+CMEE=1), when somebody asks for them
 *                 leo_cell=2: also data: AT+CGDCONT, ATD*99***1#, PPP on SMD channel DATA1, AT+CGACT=0,1
 * The way (AT on DS = smd0, dial there, PPP on DATA1 = smd1) is that of the HD2's Android: leoreference-ril.c and smd_tty.c, used as
 * documentation only.
 *
 * THE RADIO is switched on (AT+CFUN=1) in one place, cell_radio_on(), reached only by typing `cell radio on yes` on the serial line
 * with leo_cell=2. Nothing in the kernel, no sysctl and no start of the phone does it. Off (AT+CFUN=4) is always allowed with leo_cell=2.
 * Never sent: a PIN, AT+CGSN, AT+CIMI, a call to a number, a message, a band, a network lock, anything over RPC.
 * Never printed: addresses, APN password, unsolicited lines (they can hold a number); digits in rows of 8 or more are starred out.
 *
 * One thread does everything. It looks at the channels itself (no interrupt): every 2 ms while packets flow, down to 40 ms on a quiet
 * connection, once a second without one. */
#include "leo_cell_abi.h"
#include "leo_cell_ppp.h"
#include <libkern/crypto/md5.h>
enum{AT_CONNECT=5,AT_CARRIER=6};
enum{CELL_QUEUE=48,CELL_FRESH_S=20,CELL_ASK_MIN=10,CELL_ASK_MAX=600,CELL_FOREVER=0xffffffffU};
struct CellPacket{uint16_t n;uint8_t b[LEO_CELL_MTU];};
static int cellMode;                                             /* leo_cell */
static IOLock *cellLock;                                         /* cellNow, the orders, the queue, cellNet */
static bool cellWake;
static struct leo_cell_state cellNow;static uint64_t cellAnsweredAt,cellUpAt;
static struct{bool ask,emit,off,on;unsigned every;}cellWant;     /* orders not yet carried out */
static char cellApn[LEO_CELL_APN_MAX],cellUser[LEO_CELL_LOGIN_MAX],cellPassword[LEO_CELL_LOGIN_MAX];static bool cellApnNew;
static struct leo_cell_net cellNet;static bool cellNetNew;
static void (*cellEmit)(const char *);
static CellPacket *cellQueue;static unsigned cellQueueIn,cellQueueOut;
/* only the thread */
static LeoChan chData;
static struct leo_ppp *cellPpp;
static uint64_t cellAskNext,cellDialNext,cellTraffic;static unsigned cellFailures;static bool cellGone;
static uint64_t cellIn,cellOut;static unsigned cellHidden;

static void cell_mask(char *t)
{
 for(unsigned i=0;t[i];){
  unsigned n=0;while(t[i+n]>='0'&&t[i+n]<='9')n++;
  if(n>=8U)for(unsigned k=0;k<n;k++)t[i+k]='*';
  i+=n?n:1U;
 }
}
static void cell_say(const char *format,...)
{
 char t[200];va_list ap;va_start(ap,format);vsnprintf(t,sizeof(t),format,ap);va_end(ap);
 cell_mask(t);if(cellEmit)cellEmit(t);
}
static uint32_t cell_ms(void){return (uint32_t)(now_ns()/MS);}
static void cell_wake_locked(void){cellWake=true;IOLockWakeup(cellLock,&cellWake,true);}
static void cell_link(unsigned link,unsigned error)
{
 IOLockLock(cellLock);cellNow.link=link;cellNow.link_error=error;IOLockUnlock(cellLock);
}

/* ---- the data channel ---- */
static int cell_ppp_send(void *,const uint8_t *wire,uint32_t n)
{
 if(!chData.ready||!chan_is_open(&chData))return -1;
 const uint32_t head=sr32(chData.tx+HC_HEAD),tail=sr32(chData.tx+HC_TAIL);
 if(head>=chData.size||tail>=chData.size||chData.size-1U-((head-tail)&(chData.size-1U))<n+20U)return -1;   /* chan_send() would wait */
 return chan_send(&chData,wire,n)?0:-1;
}
static void cell_ppp_input(void *,const uint8_t *ip,uint32_t n)
{
 IOLockLock(cellLock);struct leo_cell_net net=cellNet;IOLockUnlock(cellLock);
 cellIn+=n;cellTraffic=now_ns();
 if(net.input)net.input(net.context,ip,n);
}
static void cell_ppp_md5(uint8_t out[16],uint8_t id,const char *secret,const uint8_t *challenge,uint32_t n)
{
 MD5_CTX c;MD5Init(&c);MD5Update(&c,&id,1);MD5Update(&c,secret,(unsigned)strlen(secret));MD5Update(&c,challenge,n);MD5Final(out,&c);
}
/* Both directions, never waits. True = something moved. */
static bool cell_pump(void)
{
 if(!cellPpp||!chData.ready)return false;
 bool moved=false;
 while(chan_pump(&chData)||chData.accLen){
  moved=true;leo_ppp_rx(cellPpp,chData.acc,chData.accLen,cell_ms());chData.accLen=0;
  if(!chData.ready)break;
 }
 if(!chan_is_open(&chData))cellGone=true;
 for(unsigned i=0;cellPpp->phase==LEO_PPP_UP&&i<CELL_QUEUE;i++){
  IOLockLock(cellLock);const bool some=cellQueueOut!=cellQueueIn;IOLockUnlock(cellLock);
  if(!some)break;
  const CellPacket *p=&cellQueue[cellQueueOut%CELL_QUEUE];       /* the writer leaves it alone until cellQueueOut moves */
  if(leo_ppp_out(cellPpp,0x21,p->b,p->n))break;                  /* the ring is full: next time */
  cellOut+=p->n;moved=true;cellTraffic=now_ns();
  IOLockLock(cellLock);cellQueueOut++;IOLockUnlock(cellLock);
 }
 leo_ppp_tick(cellPpp,cell_ms());
 return moved;
}
static unsigned cell_pace(void)
{
 if(!cellPpp||!chData.ready)return CELL_FOREVER;
 if(cellPpp->phase!=LEO_PPP_UP)return 10;
 const uint64_t quiet=now_ns()-cellTraffic;
 return quiet<300ULL*MS?2U:quiet<5000ULL*MS?10U:40U;
}
/* Sleeps at most ms, wakes early for an order or a packet, moves packets. */
static void cell_nap(unsigned ms)
{
 const unsigned pace=cell_pace();if(pace<ms)ms=pace;
 IOLockLock(cellLock);
 if(!cellWake){
  if(ms==CELL_FOREVER)(void)IOLockSleep(cellLock,&cellWake,THREAD_UNINT);
  else{AbsoluteTime until;clock_interval_to_deadline(ms,kMillisecondScale,&until);(void)IOLockSleepDeadline(cellLock,&cellWake,until,THREAD_UNINT);}
 }
 cellWake=false;IOLockUnlock(cellLock);
 (void)cell_pump();
}
static void cell_rest(unsigned ms){const uint64_t start=now_ns();do cell_nap(5);while(now_ns()-start<(uint64_t)ms*MS);}

/* ---- AT ---- */
static bool cell_at_take(void)                                   /* the `modem` command uses the same channel */
{
 for(unsigned i=0;i<600U;i++){if(OSCompareAndSwap(0,1,&atOwner))return true;cell_rest(50);}
 return false;
}
static void cell_at_leave(void){atOwner=0;}
static void cell_forget(LeoChan *c){for(uint32_t i=0;i<c->accLen;i++)c->acc[i]=0;c->accLen=0;}
/* Lines nobody asked for. Only one of them matters. The caller owns the channel. */
static void cell_at_drain(void)
{
 static const char word[]="NO CARRIER";static unsigned at;
 while(chan_pump(&chAt)||chAt.accLen){
  for(uint32_t i=0;i<chAt.accLen;i++){
   const char c=(char)chAt.acc[i];
   if(c==word[at]){if(!word[++at]){at=0;cellGone=true;}}else at=c==word[0]?1U:0U;
  }
  cell_forget(&chAt);
  if(!chAt.ready)break;
 }
}
/* Like at_query(), but the packets go on meanwhile, and it knows the answers to dialling. */
static int cell_at(const char *command,const char *want,char *out,unsigned cap,unsigned timeoutMs)
{
 char line[160];uint8_t text[40+LEO_CELL_APN_MAX+8];unsigned n=0,len=0;
 if(out)out[0]=0;
 atCme=-1;
 while(command[len]){if(len>=sizeof(text)-1U)return AT_ERROR;text[len]=(uint8_t)command[len];len++;}
 text[len++]='\r';
 for(unsigned i=0;i<64U&&chan_pump(&chAt);i++)cell_forget(&chAt);
 cell_forget(&chAt);
 if(!chan_send(&chAt,text,len))return AT_CHANNEL;
 const uint64_t start=now_ns();int result=AT_TIMEOUT;bool body=false;
 while(result==AT_TIMEOUT&&now_ns()-start<(uint64_t)timeoutMs*MS){
  if(!chan_pump(&chAt)&&!chan_is_open(&chAt)){result=AT_CHANNEL;break;}
  for(uint32_t i=0;i<chAt.accLen&&result==AT_TIMEOUT;i++){
   const char c=(char)chAt.acc[i];
   if(c!='\r'&&c!='\n'){if(n<sizeof(line)-1U)line[n++]=c;continue;}
   line[n]=0;if(!n)continue;
   n=0;const char *more;
   if(body){body=false;cellHidden++;continue;}
   if(behind(line,"+CMT:")||behind(line,"+CBM:")||behind(line,"+CDS:")){body=true;cellHidden++;continue;}
   if(behind(line,command))continue;
   if(!strncmp(line,"OK",3)||!strncmp(line,"0",2))result=AT_OK;
   else if(!strncmp(line,"CONNECT",7)||!strncmp(line,"1",2))result=AT_CONNECT;
   else if(!strncmp(line,"NO CARRIER",11)||!strncmp(line,"3",2)||!strncmp(line,"BUSY",5)||!strncmp(line,"NO DIALTONE",12))result=AT_CARRIER;
   else if((more=behind(line,"+CME ERROR:"))||(more=behind(line,"+CMS ERROR:"))){atCme=*more>='0'&&*more<='9'?(int)number(&more):-1;result=AT_CME;}
   else if(!strncmp(line,"ERROR",6)||!strncmp(line,"4",2))result=AT_ERROR;
   else if(out&&want&&!out[0]&&(more=behind(line,want)))strlcpy(out,more,cap);
   else cellHidden++;
  }
  cell_forget(&chAt);
  if(result==AT_TIMEOUT)cell_nap(5);
 }
 for(unsigned i=0;i<sizeof(line);i++)line[i]=0;
 for(unsigned i=0;i<sizeof(text);i++)text[i]=0;
 return result;
}
/* Shared memory and the AT channel. */
static bool cell_ground(void)
{
 const uint64_t start=now_ns();const uint32_t want=SMSM_INIT|SMSM_SMDINIT|SMSM_RPCINIT|SMSM_RUN;
 for(;;){
  uint32_t size=0,state=0;
  if(smem&&csr&&dmaVA){
   state=smem_item(SMEM_SMSM_STATE,&size);
   if(!state||size<12U||(sr32(state+4)&SMSM_RESET))return false;
   if((sr32(state)&want)==want)break;
  }
  if(IOLockTryLock(audioLock)){
   const bool ok=map_hardware()&&smsm_announce();IOLockUnlock(audioLock);
   if(!ok)return false;
   break;
  }
  if(now_ns()-start>=5000ULL*MS)return false;
  cell_rest(20);
 }
 if(!chan_open(&chAt,"DS",0,2000))return false;
 int r=AT_TIMEOUT;
 for(unsigned i=0;i<3U&&r==AT_TIMEOUT;i++)r=cell_at("AT",0,0,0,1500);
 return r==AT_OK;
}

/* ---- the questions ---- */
static unsigned cell_registration(const char *command,const char *prefix)
{
 static const uint8_t state[6]={LEO_CELL_REG_NONE,LEO_CELL_REG_HOME,LEO_CELL_REG_SEARCHING,LEO_CELL_REG_DENIED,LEO_CELL_REG_UNKNOWN,LEO_CELL_REG_ROAMING};
 char t[80];unsigned s=9;
 if(cell_at(command,prefix,t,sizeof(t),5000)==AT_OK&&t[0]>='0'&&t[0]<='9'){
  const char *a=t,*b=field(t,1);s=number(&a);                    /* "n,stat[,area,cell]"; unsolicited "stat[,area,cell]" */
  if(*b>='0'&&*b<='9'&&(!b[1]||b[1]==','))s=number(&b);
 }
 for(unsigned i=0;i<sizeof(t);i++)t[i]=0;                        /* area and cell */
 return s<6U?state[s]:(unsigned)LEO_CELL_REG_UNKNOWN;
}
static unsigned cell_sim(void)
{
 char t[40];const int r=cell_at("AT+CPIN?","+CPIN:",t,sizeof(t),8000);
 if(r==AT_OK&&t[0]){
  if(!strncmp(t,"READY",6))return LEO_CELL_SIM_READY;
  if(!strncmp(t,"SIM PIN",7))return LEO_CELL_SIM_NEEDS_PIN;
  return !strncmp(t,"SIM PUK",7)?LEO_CELL_SIM_NEEDS_PUK:LEO_CELL_SIM_REFUSED;
 }
 if(r!=AT_CME)return LEO_CELL_SIM_UNKNOWN;
 return atCme==10?LEO_CELL_SIM_NONE:atCme==11?LEO_CELL_SIM_NEEDS_PIN:atCme==12?LEO_CELL_SIM_NEEDS_PUK:atCme==14?LEO_CELL_SIM_BUSY:
  atCme==13||atCme==15?LEO_CELL_SIM_REFUSED:LEO_CELL_SIM_UNKNOWN;
}
static unsigned cell_bars(int dbm,unsigned voice,unsigned data)
{
 const bool on=voice==(unsigned)LEO_CELL_REG_HOME||voice==(unsigned)LEO_CELL_REG_ROAMING||data==(unsigned)LEO_CELL_REG_HOME||data==(unsigned)LEO_CELL_REG_ROAMING;
 return !on||!dbm?0U:dbm>=-79?5U:dbm>=-87?4U:dbm>=-95?3U:dbm>=-103?2U:1U;
}
/* The caller owns the AT channel. False = the modem does not answer. */
static bool cell_round(void)
{
 char t[80];const char *p;
 struct leo_cell_state s;bzero(&s,sizeof(s));
 IOLockLock(cellLock);cellNow.asked=LEO_CELL_ASK_NOW;IOLockUnlock(cellLock);
 bool ok=cell_ground();
 if(ok){
  (void)cell_at("AT+CMEE=1",0,0,0,3000);
  if(cell_at("AT+CFUN?","+CFUN:",t,sizeof(t),5000)==AT_OK&&t[0]>='0'&&t[0]<='9'){p=t;const unsigned v=number(&p);s.radio=v==1U?LEO_CELL_RADIO_ON:v==0U||v==4U?LEO_CELL_RADIO_OFF:LEO_CELL_RADIO_UNKNOWN;}
  s.sim=cell_sim();
  if(cell_at("AT+CSQ","+CSQ:",t,sizeof(t),5000)==AT_OK&&t[0]>='0'&&t[0]<='9'){p=t;const unsigned v=number(&p);if(v<=31U)s.signal=-113+2*(int)v;}
  s.voice=cell_registration("AT+CREG?","+CREG:");
  s.data=cell_registration("AT+CGREG?","+CGREG:");
  if(cell_at("AT+COPS?","+COPS:",t,sizeof(t),10000)==AT_OK){     /* mode[,format,"name"[,access]] */
   unsigned n=0;p=t;while(*p&&*p!='"')p++;
   if(*p)for(p++;*p&&*p!='"'&&n<sizeof(s.carrier)-1U;p++)s.carrier[n++]=*p;
   s.carrier[n]=0;cell_mask(s.carrier);
   if(n){unsigned v=99;if(*p=='"'&&p[1]==','){p+=2;v=number(&p);}
    s.access=v==0U||v==1U?LEO_CELL_ACCESS_GSM:v==3U?LEO_CELL_ACCESS_EDGE:v==2U?LEO_CELL_ACCESS_3G:v>=4U&&v<=6U?LEO_CELL_ACCESS_HSPA:LEO_CELL_ACCESS_NONE;}
  }
  for(unsigned i=0;i<sizeof(t);i++)t[i]=0;
  ok=chAt.ready;
 }
 IOLockLock(cellLock);
 if(ok){
  cellNow.radio=s.radio;cellNow.sim=s.sim;cellNow.voice=s.voice;cellNow.data=s.data;cellNow.access=s.access;cellNow.signal=s.signal;
  cellNow.bars=cell_bars(s.signal,s.voice,s.data);memcpy(cellNow.carrier,s.carrier,sizeof(cellNow.carrier));cellAnsweredAt=now_ns();
 }
 cellNow.asked=ok?LEO_CELL_ASK_DONE:LEO_CELL_ASK_FAILED;
 IOLockUnlock(cellLock);
 return ok;
}

/* ---- the connection ---- */
static void cell_tell_net(bool up)
{
 struct leo_cell_link l;bzero(&l,sizeof(l));
 IOLockLock(cellLock);
 struct leo_cell_net net=cellNet;cellNetNew=false;
 if(up){l.up=1;l.mtu=cellNow.mtu;memcpy(l.ip,cellNow.ip,4);memcpy(l.peer,cellNow.peer,4);memcpy(l.dns,cellNow.dns,8);}
 IOLockUnlock(cellLock);
 if(net.link)net.link(net.context,&l);
 bzero(&l,sizeof(l));
}
/* Ends it on both sides. hang = also tell the modem on the AT channel, which the caller owns. */
static void cell_down(unsigned error,bool hang)
{
 IOLockLock(cellLock);
 const bool was=cellNow.link==(unsigned)LEO_CELL_LINK_UP;
 cellNow.link=LEO_CELL_LINK_CLOSING;cellNow.link_error=error;cellNow.mtu=0;cellUpAt=0;
 bzero(cellNow.ip,4);bzero(cellNow.peer,4);bzero(cellNow.dns,8);cellQueueOut=cellQueueIn;
 IOLockUnlock(cellLock);
 if(was)cell_tell_net(false);
 if(chData.ready){
  if(cellPpp->phase!=LEO_PPP_DEAD){
   leo_ppp_close(cellPpp,cell_ms());
   const uint64_t start=now_ns();while(cellPpp->phase!=LEO_PPP_DEAD&&!cellGone&&now_ns()-start<7000ULL*MS)cell_nap(10);
  }
  if(chan_is_open(&chData))chan_set_state(&chData,SS_CLOSED);
  chData.ready=false;
 }
 cellPpp->phase=LEO_PPP_DEAD;cellGone=false;
 if(hang&&chAt.ready)(void)cell_at("AT+CGACT=0,1",0,0,0,10000);
 IOLog("leo-cell: connection ended, reason %u\n",error);
 cell_link(LEO_CELL_LINK_DOWN,error);
}
static unsigned cell_may_dial(void)
{
 IOLockLock(cellLock);const struct leo_cell_state s=cellNow;IOLockUnlock(cellLock);
 if(!s.apn_set)return LEO_CELL_E_NO_APN;
 if(s.asked!=(unsigned)LEO_CELL_ASK_DONE)return LEO_CELL_E_NO_MODEM;
 if(s.radio!=(unsigned)LEO_CELL_RADIO_ON)return LEO_CELL_E_RADIO_OFF;
 if(s.sim!=(unsigned)LEO_CELL_SIM_READY)return LEO_CELL_E_SIM;
 if(s.data==(unsigned)LEO_CELL_REG_ROAMING)return s.roaming_allowed?LEO_CELL_E_NONE:LEO_CELL_E_ROAMING;
 return s.data==(unsigned)LEO_CELL_REG_HOME?LEO_CELL_E_NONE:LEO_CELL_E_NOT_REGISTERED;
}
static bool cell_still_wanted(void)
{
 IOLockLock(cellLock);const bool yes=cellNow.data_wanted&&!cellWant.off;IOLockUnlock(cellLock);return yes;
}
/* The caller owns the AT channel. Returns LEO_CELL_E_... */
static unsigned cell_dial(void)
{
 char apn[LEO_CELL_APN_MAX],command[40+LEO_CELL_APN_MAX],t[2*LEO_CELL_APN_MAX];
 cell_link(LEO_CELL_LINK_DIALLING,LEO_CELL_E_NONE);
 IOLockLock(cellLock);
 memcpy(apn,cellApn,sizeof(apn));memcpy(cellPpp->user,cellUser,sizeof(cellUser));memcpy(cellPpp->password,cellPassword,sizeof(cellPassword));cellApnNew=false;
 IOLockUnlock(cellLock);
 /* The modem keeps this list itself. It is written only when it has something else. */
 snprintf(command,sizeof(command),"1,\"IP\",\"%s\",",apn);
 if(cell_at("AT+CGDCONT?","+CGDCONT:",t,sizeof(t),5000)!=AT_OK||!behind(t,command)){
  snprintf(command,sizeof(command),"AT+CGDCONT=1,\"IP\",\"%s\",,0,0",apn);
  if(cell_at(command,0,0,0,10000)!=AT_OK)return LEO_CELL_E_DIAL;
 }
 cellGone=false;
 const int r=cell_at("ATD*99***1#",0,0,0,15000);
 /* Android's library goes on without having read an answer ("read always failed, not sure why"), so silence is no refusal.
  * A late NO CARRIER is still seen by the loop below. */
 if(r!=AT_CONNECT&&r!=AT_OK&&r!=AT_TIMEOUT)return LEO_CELL_E_DIAL;
 if(!chan_open(&chData,"DATA1",0,3000))return LEO_CELL_E_DIAL;
 cell_link(LEO_CELL_LINK_LOGIN,LEO_CELL_E_NONE);
 cellPpp->magic=(uint32_t)now_ns()|1U;
 leo_ppp_start(cellPpp,cell_ms());
 const uint64_t start=now_ns();
 while(cellPpp->phase!=LEO_PPP_UP&&cellPpp->phase!=LEO_PPP_DEAD&&!cellGone&&now_ns()-start<90000ULL*MS&&cell_still_wanted()){cell_nap(10);cell_at_drain();}
 for(unsigned i=0;i<sizeof(cellPpp->password);i++)cellPpp->password[i]=0;
 if(cellPpp->phase!=LEO_PPP_UP)return cellPpp->error==LEO_PPP_E_LOGIN?LEO_CELL_E_LOGIN:cellPpp->error==LEO_PPP_E_ADDRESS?LEO_CELL_E_NO_ADDRESS:cellGone?LEO_CELL_E_LOST:LEO_CELL_E_PPP;
 IOLockLock(cellLock);
 memcpy(cellNow.ip,cellPpp->ip,4);memcpy(cellNow.peer,cellPpp->peer,4);memcpy(cellNow.dns,cellPpp->dns,8);cellNow.mtu=cellPpp->mtu;
 cellQueueOut=cellQueueIn;cellNow.link_count++;cellNow.link=LEO_CELL_LINK_UP;cellNow.link_error=LEO_CELL_E_NONE;cellUpAt=now_ns();
 const unsigned names=(leo_ppp_zero(cellNow.dns[0])?0U:1U)+(leo_ppp_zero(cellNow.dns[1])?0U:1U);
 IOLockUnlock(cellLock);
 cellTraffic=now_ns();
 IOLog("leo-cell: connected, mtu %u, name servers %u\n",cellPpp->mtu,names);
 cell_tell_net(true);
 return LEO_CELL_E_NONE;
}

/* ---- radio ---- */
static void cell_radio_off(void)
{
 int r=AT_CHANNEL;
 if(cell_ground()){r=cell_at("AT+CFUN=4",0,0,0,15000);if(r==AT_ERROR||r==AT_CME)r=cell_at("AT+CFUN=0",0,0,0,15000);}
 IOLog("leo-cell: radio off, %s\n",r==AT_OK?"done":"NOT confirmed");
 cell_say("cell: radio off: %s\n",r==AT_OK?"done":at_why(r));
}
/* Only from `cell radio on yes`. */
static void cell_radio_on(void)
{
 int r=AT_CHANNEL;char t[80];
 if(cell_ground()){
  r=cell_at("AT+CFUN=1",0,0,0,15000);
  /* "+COPS: 2" = told to stay off every network: choose one by itself again */
  if(r==AT_OK){cell_rest(1500);if(cell_at("AT+COPS?","+COPS:",t,sizeof(t),10000)==AT_OK&&t[0]=='2'&&(!t[1]||t[1]==','))(void)cell_at("AT+COPS=0",0,0,0,60000);}
 }
 IOLog("leo-cell: radio on, typed at the serial line, %s\n",r==AT_OK?"done":"NOT confirmed");
 cell_say("cell: radio on: %s\n",r==AT_OK?"done; finding the network can take a minute or two: type `cell` again":at_why(r));
}

/* ---- text ---- */
static void cell_report(void)
{
 static const char *const radio[3]={"not known","on","off"},*const sim[7]={"not known","no SIM card","present, ready","PIN needed: take the PIN off in another phone","PUK needed","busy","refused"};
 static const char *const reg[6]={"not known","not registered, not searching","searching","registered, home network","registered, roaming","denied"};
 static const char *const access[5]={"","GSM","EDGE","3G","3G HSPA"},*const link[6]={"down","dialling","logging in","UP","closing","waiting, tries again"};
 static const char *const why[12]={"","the modem does not answer","the radio is off","the SIM is not ready","not registered for data","roaming is not allowed","no APN set",
  "the modem refused to dial","no PPP answer","login refused","no address from the network","the connection was lost"};
 struct leo_cell_state s;ios6leo_cell_state(&s);
 if(s.asked==(unsigned)LEO_CELL_ASK_FAILED)cell_say("cell: the modem does not answer (see: modem ch)\n");
 if(s.age<0)cell_say("cell: nothing known yet\n");
 else{
  cell_say(" radio     %s\n SIM       %s\n",radio[s.radio],sim[s.sim]);
  if(s.signal)cell_say(" signal    %d dBm, %u of 5 bars\n",s.signal,s.bars);else cell_say(" signal    none measured\n");
  cell_say(" voice/SMS %s\n data      %s\n network   %s%s%s\n answers are %d s old\n",reg[s.voice],reg[s.data],s.carrier[0]?s.carrier:"none",s.access?", ":"",access[s.access],s.age);
 }
 if(cellMode==2){
  cell_say(" link      %s%s%s\n",link[s.link],s.link_error?": ":"",why[s.link_error]);
  cell_say(" data %s, roaming %s, APN %s\n",s.data_wanted?"wanted":"not wanted",s.roaming_allowed?"allowed":"not allowed",s.apn_set?"set":"not set");
  if(s.link==(unsigned)LEO_CELL_LINK_UP)cell_say(" up %u s, connection %u, mtu %u, address and %u name servers received (not shown)\n",s.link_seconds,s.link_count,s.mtu,(leo_ppp_zero(s.dns[0])?0U:1U)+(leo_ppp_zero(s.dns[1])?0U:1U));
  cell_say(" in %u KB, out %u KB, bad frames %u, lines not shown %u\n",s.in_kb,s.out_kb,cellPpp->bad,cellHidden);
 }
 bzero(&s,sizeof(s));
}

/* ---- thread ---- */
/* While connected the modem is asked at least once a minute: a network abroad must not go unnoticed. */
static unsigned cell_every(void)
{
 return cellWant.every?cellWant.every:cellNow.link==(unsigned)LEO_CELL_LINK_UP?60U:0U;
}
static unsigned cell_step(void)
{
 IOLockLock(cellLock);
 const uint64_t now=now_ns();
 const bool off=cellWant.off,on=cellWant.on,ask=cellWant.ask,say=cellWant.emit,want=cellNow.data_wanted!=0,tell=cellNetNew,again=cellApnNew;
 const unsigned link=cellNow.link,home=cellNow.data,roaming=cellNow.roaming_allowed;
 cellWant.off=cellWant.on=cellWant.ask=cellWant.emit=false;
 IOLockUnlock(cellLock);
 const bool up=link==(unsigned)LEO_CELL_LINK_UP;
 const unsigned every=cell_every();const bool due=every&&now>=cellAskNext;
 if(chAt.ready&&OSCompareAndSwap(0,1,&atOwner)){cell_at_drain();cell_at_leave();}
 if(up){
  if(!cellPpp||cellPpp->phase==LEO_PPP_DEAD)cellGone=true;
  if(cellGone&&cellPpp){
   const bool own=cell_at_take();cell_down(LEO_CELL_E_LOST,own);if(own)cell_at_leave();
   cellFailures=0;cellDialNext=now_ns()+3000ULL*MS;if(want)cell_link(LEO_CELL_LINK_WAITING,LEO_CELL_E_LOST);
  }else if(!want||off||again||(home==(unsigned)LEO_CELL_REG_ROAMING&&!roaming)){
   const bool own=cell_at_take();cell_down(!want||off||again?LEO_CELL_E_NONE:LEO_CELL_E_ROAMING,own);if(own)cell_at_leave();
   cellFailures=0;cellDialNext=0;
  }else if(tell)cell_tell_net(true);
 }else if(!want&&link==(unsigned)LEO_CELL_LINK_WAITING)cell_link(LEO_CELL_LINK_DOWN,LEO_CELL_E_NONE);
 const bool dial=want&&!off&&(!up||again)&&now_ns()>=cellDialNext;
 if((off||on||ask||due||dial)&&cell_at_take()){
  if(off)cell_radio_off();
  if(on)cell_radio_on();
  const bool fresh=cellAnsweredAt&&now_ns()-cellAnsweredAt<(uint64_t)CELL_FRESH_S*1000ULL*MS;
  if(off||on||ask||due||!fresh)(void)cell_round();
  if(due||ask)cellAskNext=now_ns()+(uint64_t)every*1000ULL*MS;
  if(dial&&cell_still_wanted()){
   unsigned e=cell_may_dial();
   if(!e){e=cell_dial();if(e)cell_down(e,true);}
   if(e){
    static const uint16_t pause[5]={5,15,60,120,300};           /* seconds; a network that refuses is not to be flooded */
    if(!cell_still_wanted())cell_link(LEO_CELL_LINK_DOWN,LEO_CELL_E_NONE);
    else{cell_link(LEO_CELL_LINK_WAITING,e);cellDialNext=now_ns()+(uint64_t)pause[cellFailures<4U?cellFailures:4U]*1000ULL*MS;cellFailures++;}
   }else cellFailures=0;
  }
  cell_at_leave();
 }
 if(say){cell_report();cell_say("hd2> ");}
 /* how long there is nothing to do */
 IOLockLock(cellLock);
 const uint64_t end=now_ns();uint64_t ns=chAt.ready?1000ULL*MS:~0ULL;
 if(cell_every()){const uint64_t d=cellAskNext>end?cellAskNext-end:0;if(d<ns)ns=d;}
 if(cellNow.data_wanted&&cellNow.link!=(unsigned)LEO_CELL_LINK_UP){const uint64_t d=cellDialNext>end?cellDialNext-end:0;if(d<ns)ns=d;}
 /* an order that came while this step ran has already used up its wake */
 const bool isUp=cellNow.link==(unsigned)LEO_CELL_LINK_UP;
 if(cellWant.ask||cellWant.emit||cellWant.off||cellWant.on||(isUp&&(cellGone||cellNetNew||cellApnNew||!cellNow.data_wanted))||(!cellNow.data_wanted&&cellNow.link==(unsigned)LEO_CELL_LINK_WAITING))ns=0;
 IOLockUnlock(cellLock);
 return ns==~0ULL?(unsigned)CELL_FOREVER:(unsigned)(ns/MS)+1U;
}
static void cell_thread(void *,wait_result_t)
{
 for(;;)cell_nap(cell_step());
}
static void cell_register(void)
{
 int mode=0;(void)PE_parse_boot_argn("leo_cell",&mode,sizeof(mode));
 if((mode!=1&&mode!=2)||cellLock)return;
 if(!audioLock)audioLock=IOLockAlloc();
 if(mode==2){
  cellPpp=(struct leo_ppp *)IOMalloc(sizeof(*cellPpp));cellQueue=(CellPacket *)IOMalloc(CELL_QUEUE*sizeof(*cellQueue));
  if(!cellPpp||!cellQueue)return;
  bzero(cellPpp,sizeof(*cellPpp));cellPpp->send=cell_ppp_send;cellPpp->input=cell_ppp_input;cellPpp->md5=cell_ppp_md5;
 }
 IOLock *lock=IOLockAlloc();if(!lock||!audioLock)return;
 cellLock=lock;cellMode=mode;
 thread_t t=THREAD_NULL;
 if(kernel_thread_start_priority(cell_thread,0,IOS6_LEO_BACKGROUND_THREAD_PRIORITY,&t)==KERN_SUCCESS)thread_deallocate(t);
 else{cellMode=0;IOLog("leo-cell: no thread\n");}
}

/* ---- the border ---- */
extern "C" void ios6leo_cell_state(struct leo_cell_state *s)
{
 bzero(s,sizeof(*s));s->version=LEO_CELL_VERSION;s->age=-1;
 if(!cellMode)return;
 IOLockLock(cellLock);
 *s=cellNow;
 const uint64_t now=now_ns(),at=cellAnsweredAt,up=cellUpAt;
 IOLockUnlock(cellLock);
 s->version=LEO_CELL_VERSION;s->have=(unsigned)LEO_CELL_CAN_ASK|(cellMode==2?(unsigned)LEO_CELL_CAN_DATA:0U);
 s->age=at?(int)((now-at)/(1000ULL*MS)):-1;s->link_seconds=up?(unsigned)((now-up)/(1000ULL*MS)):0U;
 s->in_kb=(unsigned)(cellIn>>10);s->out_kb=(unsigned)(cellOut>>10);
}
static bool cell_text_ok(const char *t,unsigned cap)             /* no quote, comma or control character can get into a command */
{
 for(unsigned i=0;i<cap;i++){
  const char c=t[i];if(!c)return true;
  if(!((c>='a'&&c<='z')||(c>='A'&&c<='Z')||(c>='0'&&c<='9')||c=='.'||c=='-'||c=='_'||c=='@'||c=='+'))return false;
 }
 return false;
}
extern "C" int ios6leo_cell_set(const struct leo_cell_set *s)
{
 if(!cellMode||s->version!=(unsigned)LEO_CELL_VERSION)return -1;
 const unsigned v=s->value;const bool data=cellMode==2;int r=0;
 if(s->key==(unsigned)LEO_CELL_APN&&(v||!cell_text_ok(s->apn,sizeof(s->apn))||!cell_text_ok(s->user,sizeof(s->user))||!cell_text_ok(s->password,sizeof(s->password))))return -1;
 IOLockLock(cellLock);
 switch(s->key){
 case LEO_CELL_ASK:
  if(v==1U)cellWant.ask=true;
  else if(!v)cellWant.every=0;
  else if(v>=(unsigned)CELL_ASK_MIN&&v<=(unsigned)CELL_ASK_MAX){cellWant.every=v;cellWant.ask=true;}
  else r=-1;
  break;
 case LEO_CELL_APN:
  if(memcmp(cellApn,s->apn,strlen(s->apn)+1U)||memcmp(cellUser,s->user,strlen(s->user)+1U)||memcmp(cellPassword,s->password,strlen(s->password)+1U)){
   bzero(cellApn,sizeof(cellApn));bzero(cellUser,sizeof(cellUser));bzero(cellPassword,sizeof(cellPassword));
   strlcpy(cellApn,s->apn,sizeof(cellApn));strlcpy(cellUser,s->user,sizeof(cellUser));strlcpy(cellPassword,s->password,sizeof(cellPassword));
   cellNow.apn_set=cellApn[0]!=0;cellApnNew=true;cellDialNext=0;cellFailures=0;
  }
  break;
 case LEO_CELL_DATA:
  if(!data||v>1U)r=-1;else{if(v&&!cellNow.data_wanted){cellDialNext=0;cellFailures=0;}cellNow.data_wanted=v;}
  break;
 case LEO_CELL_ROAMING:if(v>1U)r=-1;else{cellNow.roaming_allowed=v;if(v)cellDialNext=0;}break;
 case LEO_CELL_PLANE:
  if(!data||v>1U)r=-1;else if(v){cellNow.data_wanted=0;cellWant.off=true;cellWant.on=false;}
  break;
 default:r=-1;
 }
 if(!r)cell_wake_locked();
 IOLockUnlock(cellLock);
 return r;
}
extern "C" int ios6leo_cell_attach(const struct leo_cell_net *net)
{
 if(cellMode!=2||!net||!net->link||!net->input)return -1;
 IOLockLock(cellLock);
 const bool taken=cellNet.input!=0;
 if(!taken){cellNet=*net;cellNetNew=true;cell_wake_locked();}
 IOLockUnlock(cellLock);
 return taken?-1:0;
}
extern "C" int ios6leo_cell_output(const unsigned char *ip,unsigned bytes)
{
 if(cellMode!=2)return -1;
 int r=-1;
 IOLockLock(cellLock);
 if(cellNow.link==(unsigned)LEO_CELL_LINK_UP&&bytes>=20U&&bytes<=cellNow.mtu&&bytes<=(unsigned)LEO_CELL_MTU&&ip[0]>>4==4){
  if(cellQueueIn-cellQueueOut>=(unsigned)CELL_QUEUE)r=1;
  else{CellPacket *p=&cellQueue[cellQueueIn%CELL_QUEUE];p->n=(uint16_t)bytes;memcpy(p->b,ip,bytes);cellQueueIn++;r=0;cell_wake_locked();}
 }
 IOLockUnlock(cellLock);
 return r;
}

/* cell | cell ask N | cell apn NAME [USER PASSWORD] | cell data on|off | cell roaming on|off | cell radio off | cell radio on [yes] */
static const char *cell_word(const char *s,char *out,unsigned cap)
{
 unsigned n=0;while(*s==' ')s++;
 while(*s&&*s!=' '&&n<cap-1U)out[n++]=*s++;
 out[n]=0;return s;
}
extern "C" void ios6leo_cell_command(const char *rest,void (*emit)(const char *))
{
 char what[10],arg[LEO_CELL_APN_MAX];struct leo_cell_set s;
 if(!cellMode){emit("cell: off (needs leo_cell=1 or 2)\n");return;}
 bzero(&s,sizeof(s));s.version=LEO_CELL_VERSION;
 IOLockLock(cellLock);cellEmit=emit;IOLockUnlock(cellLock);
 rest=cell_word(rest,what,sizeof(what));
 if(!what[0]){
  IOLockLock(cellLock);cellWant.ask=cellWant.emit=true;cell_wake_locked();IOLockUnlock(cellLock);
  emit("cell: asking the modem\n");return;
 }
 const char *more=cell_word(rest,arg,sizeof(arg));
 const bool on=!strncmp(arg,"on",3),off=!strncmp(arg,"off",4);bool good=true;
 if(!strncmp(what,"ask",4)){const char *p=arg;s.key=LEO_CELL_ASK;s.value=number(&p);good=p!=arg&&!*p;}
 else if(!strncmp(what,"apn",4)){s.key=LEO_CELL_APN;strlcpy(s.apn,arg,sizeof(s.apn));more=cell_word(more,s.user,sizeof(s.user));(void)cell_word(more,s.password,sizeof(s.password));}
 else if(!strncmp(what,"data",5)){s.key=LEO_CELL_DATA;s.value=on;good=on||off;}
 else if(!strncmp(what,"roaming",8)){s.key=LEO_CELL_ROAMING;s.value=on;good=on||off;}
 else if(!strncmp(what,"radio",6)&&off){s.key=LEO_CELL_PLANE;s.value=1;}
 else if(!strncmp(what,"radio",6)&&on&&cellMode==2){
  (void)cell_word(more,arg,sizeof(arg));
  if(strncmp(arg,"yes",4)){emit("cell: this makes the phone transmit. The owner has to agree each time. To do it: cell radio on yes\n");return;}
  IOLockLock(cellLock);cellWant.on=cellWant.emit=true;cellWant.off=false;cell_wake_locked();IOLockUnlock(cellLock);
  emit("cell: radio goes on\n");return;
 }else good=false;
 if(!good)emit("usage: cell | cell ask SECONDS | cell apn NAME [USER PASSWORD] | cell data on|off | cell roaming on|off | cell radio off | cell radio on\n");
 else emit(ios6leo_cell_set(&s)?"cell: refused (needs leo_cell=2, or a wrong value)\n":"cell: ok\n");
 bzero(&s,sizeof(s));bzero(arg,sizeof(arg));
}
