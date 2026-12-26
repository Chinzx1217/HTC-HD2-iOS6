"""apply.py [at DIR] [check | write [my-lock] | undo [my-lock]]   Wi-Fi: a phone hotspot must be in the list, and `wifi why` tells what a scan did.

Boot argument leo_wifi_scan, default 0 = the scan as before (only counted):
  1  a scan is two passes over all channels: active (3 probes, 80 ms), then listening only (130 ms, longer than one beacon interval);
     networks stay for 30 s when a scan misses them; one record that does not parse costs that record, not the whole reply;
     a refused step is tried again or done another way instead of ending the scan;
     once per radio start: which channels are allowed; when 12 or 13 are missing, country DE (channels 1 to 13, ETSI power limits; the board's
     own power limit stays); dwell times for the chip's own search when joining a name;
     a network that demands protected management frames, or has WPA3 only, is listed as not supported; WPA2 with a TKIP group key is joined
  2  as 1, but the country is never touched
`wifi why` (monitor command) and one log line per scan: channels, records, reasons for dropped ones. Never a name, an address or a key."""
import os
import sys

sys.dont_write_bytecode = True
W = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
R, H, C, K, U = 'leo_wifi_runtime.h', 'leo_wifi_sdio.h', 'leo_wifi_sdio.c', 'IOS6LeoWiFiController.cpp', 'IOS6LeoUSBSerial.cpp'

EDITS = [
    (R, ' int16_t rssi;uint16_t capability;\n};\n',
     ' int16_t rssi;uint16_t capability;\n uint16_t ies;uint8_t akm,flags; /* as leo_wifi_scan_entry; not published */\n};\n'),
    # ---- session ----
    (H, 'struct leo_wifi_scan_entry {uint8_t bssid[6],ssid[32],ssid_size;int16_t rssi;uint16_t chanspec,capability;uint8_t security,channel;};\n',
     '''struct leo_wifi_scan_entry {uint8_t bssid[6],ssid[32],ssid_size;int16_t rssi;uint16_t chanspec,capability;uint8_t security,channel;
 uint16_t ies;uint8_t akm,flags; /* bytes of elements; LEO_WIFI_AKM_*, LEO_WIFI_SCAN_* */};
enum {LEO_WIFI_AKM_8021X=1,LEO_WIFI_AKM_PSK=2,LEO_WIFI_AKM_PSK256=4,LEO_WIFI_AKM_SAE=8,LEO_WIFI_AKM_OTHER=16};
enum {LEO_WIFI_SCAN_MFPC=1,LEO_WIFI_SCAN_MFPR=2,LEO_WIFI_SCAN_TKIP_GROUP=4,LEO_WIFI_SCAN_CCMP=8,LEO_WIFI_SCAN_WPA1=16,LEO_WIFI_SCAN_ODD=32};
/* What the last scan did, for `wifi why`: counts only, never a name or an address. */
enum {LEO_WIFI_DROP_VERSION=1,LEO_WIFI_DROP_SIZE,LEO_WIFI_DROP_ELEMENTS,LEO_WIFI_DROP_NAME,LEO_WIFI_DROP_FULL,LEO_WIFI_DROP_OLD};
struct leo_wifi_scan_why {
 uint32_t mode;                       /* leo_wifi_scan */
 uint32_t channels;int channels_result;char country[4];int country_result; /* bit n = channel n allowed; result 1 = not asked */
 uint32_t country_set;int country_set_result;
 uint32_t passes,starts,resumes,refused,refused_status,refused_command,waited;
 uint32_t replies,partial,records,kept,ms;
 uint32_t seen[2][15];                /* records per pass and channel, 0 = channel unknown */
 uint32_t drops[7];                   /* by reason */
 uint32_t last;struct {uint8_t reason,channel;int16_t rssi;uint32_t ies;} drop[8];
};
void leo_wifi_scan_drop(struct leo_wifi_scan_why *,unsigned reason,unsigned channel,int rssi,uint32_t ies);
/* Before a scan or join. why = where to count, mode = leo_wifi_scan, pass 0 active, 1 listening only. mode 0 changes nothing on the wire. */
void leo_wifi_session_scan_plan(struct leo_wifi_session *,struct leo_wifi_scan_why *why,unsigned mode,unsigned pass);
/* The next join: the network's group key is TKIP. */
void leo_wifi_session_group_tkip(struct leo_wifi_session *,int);
'''),
    (C, ' uint32_t rx_limit;struct ethernet_slot tx[LEO_WIFI_SESSION_QUEUE],rx[LEO_WIFI_SESSION_RX];\n};\n',
     ' uint32_t rx_limit;struct ethernet_slot tx[LEO_WIFI_SESSION_QUEUE],rx[LEO_WIFI_SESSION_RX];\n'
     ' struct leo_wifi_scan_why *why;uint32_t scan_mode,scan_pass,region_done,group_tkip;\n};\n'),
    (C, '/* Drain the already queued event backlog while candidacy is disabled. One\n', '''void leo_wifi_session_scan_plan(struct leo_wifi_session *s,struct leo_wifi_scan_why *why,unsigned mode,unsigned pass){
 if(session_valid(s)){s->why=why;s->scan_mode=why?mode:0U;s->scan_pass=pass&1U;}
}
void leo_wifi_session_group_tkip(struct leo_wifi_session *s,int on){if(session_valid(s))s->group_tkip=on!=0;}
static int session_channels(struct leo_wifi_session *s){
 uint8_t b[4U+4U*64U];uint32_t i,n=0,v;int e;for(i=0;i<sizeof(b);i++)b[i]=0;save_le32(b,64);
 e=leo_wifi_session_ioctl(s,217,0,b,sizeof(b),&n,2000000U);s->why->channels_result=e;if(e)return e; /* WLC_GET_VALID_CHANNELS */
 s->why->channels=0;v=n>=4U?load_le32(b):0U;
 for(i=0;i<v&&i<64U&&8U+4U*i<=n;i++){uint32_t c=load_le32(b+4U+4U*i);if(c&&c<15U)s->why->channels|=1U<<c;}
 return 0;
}
/* Once per radio start, interface down, leo_wifi_scan=1 or 2. Dwell times for the chip's own search for a name (WLC_SET_SCAN_CHANNEL_TIME,
 * _UNASSOC_TIME, _PASSIVE_TIME): those of the Android driver for this chip. The country only when channel 12 or 13 is missing. No power value is
 * ever written. The firmware may refuse each of these (-19): then it stays as it was. */
static int session_region(struct leo_wifi_session *s){
 static const uint32_t dwell[3][2]={{185,40},{187,80},{258,130}};uint8_t b[4];uint32_t i,n=0;int e;
 if(!s->scan_mode||s->region_done)return 0;
 for(i=0;i<3U;i++){e=session_integer(s,dwell[i][0],dwell[i][1]);if(e&&e!=-19)return e;}
 for(i=0;i<4U;i++)b[i]=0;
 e=leo_wifi_session_ioctl(s,83,0,b,4,&n,2000000U);if(e&&e!=-19)return e; /* WLC_GET_COUNTRY */
 s->why->country_result=e;for(i=0;i<4U;i++)s->why->country[i]=!e&&i<3U&&i<n&&b[i]>32U&&b[i]<127U?(char)b[i]:0;
 e=session_channels(s);if(e&&e!=-19)return e;
 if(s->scan_mode==1U&&!e&&(s->why->channels&0x3000U)!=0x3000U){
  b[0]='D';b[1]='E';b[2]=b[3]=0;e=session_command(s,84,1,b,4);if(e&&e!=-19)return e; /* WLC_SET_COUNTRY */
  s->why->country_set=1;s->why->country_set_result=e;
  if(!e){e=session_channels(s);if(e&&e!=-19)return e;}
 }
 s->region_done=1;return 0;
}
/* Drain the already queued event backlog while candidacy is disabled. One
'''),
    (C, ' e=session_events(s);if(e)goto fail;\n e=session_integer(s,118,0);if(e)goto fail;e=session_integer(s,20,1);if(e)goto fail;\n',
     ' e=session_events(s);if(e)goto fail;e=session_region(s);if(e)goto fail;\n e=session_integer(s,118,0);if(e)goto fail;e=session_integer(s,20,1);if(e)goto fail;\n'),
    (C, ' e=session_integer(s,134,security==2U?4U:0U);if(e)goto fail;\n',
     ' e=session_integer(s,134,security==2U?(s->group_tkip?6U:4U):0U);if(e)goto fail; /* AES, with a TKIP group key AES|TKIP */\n'),
    # ---- records ----
    (C, 'static unsigned scan_security(const uint8_t *v){\n', '''void leo_wifi_scan_drop(struct leo_wifi_scan_why *w,unsigned reason,unsigned channel,int rssi,uint32_t ies){
 uint32_t i;if(!w||!reason||reason>6U)return;
 ++w->drops[reason];i=w->last++&7U;w->drop[i].reason=(uint8_t)reason;w->drop[i].channel=(uint8_t)channel;w->drop[i].rssi=(int16_t)rssi;w->drop[i].ies=ies;
}
static unsigned rsn_suite(const uint8_t *d){return d[0]==0&&d[1]==0x0fU&&d[2]==0xacU?d[3]:255U;}
/* leo_wifi_scan=1, 2: the same rule as scan_security (RSN, PSK, pairwise CCMP), and in addition what else the network says. An access point that
 * demands protected management frames (RSN capability bit 6) refuses this firmware, so that is OTHER. PSK beside SAE is an ordinary WPA2 network. */
static void scan_details(const uint8_t *v,struct leo_wifi_scan_entry *o){
 uint32_t at=v[116]|((uint32_t)v[117]<<8),left=load_le32(v+120),len,p,c,k;const uint8_t *d;unsigned rsn=0,t;
 o->ies=(uint16_t)(left>65535U?65535U:left);o->akm=o->flags=0;
 while(left>=2U){
  len=v[at+1];if(len>left-2U){o->flags|=LEO_WIFI_SCAN_ODD;break;}d=v+at+2U;
  if(v[at]==48U&&len>=2U&&!rsn){
   rsn=1;p=2U;
   if(len-p<4U){o->flags|=LEO_WIFI_SCAN_CCMP;o->akm|=LEO_WIFI_AKM_8021X;goto next;}
   if(rsn_suite(d+p)==2U)o->flags|=LEO_WIFI_SCAN_TKIP_GROUP;p+=4U;
   if(len-p<2U){o->flags|=LEO_WIFI_SCAN_CCMP;o->akm|=LEO_WIFI_AKM_8021X;goto next;}
   c=d[p]|((uint32_t)d[p+1]<<8);p+=2U;if(c>(len-p)/4U){o->flags|=LEO_WIFI_SCAN_ODD;goto next;}
   for(k=0;k<c;k++,p+=4U)if(rsn_suite(d+p)==4U)o->flags|=LEO_WIFI_SCAN_CCMP;
   if(len-p<2U){o->akm|=LEO_WIFI_AKM_8021X;goto next;}
   c=d[p]|((uint32_t)d[p+1]<<8);p+=2U;if(c>(len-p)/4U){o->flags|=LEO_WIFI_SCAN_ODD;goto next;}
   for(k=0;k<c;k++,p+=4U){
    t=rsn_suite(d+p);
    o->akm|=t==1U?LEO_WIFI_AKM_8021X:t==2U?LEO_WIFI_AKM_PSK:t==6U?LEO_WIFI_AKM_PSK256:t==8U||t==24U?LEO_WIFI_AKM_SAE:LEO_WIFI_AKM_OTHER;
   }
   if(len-p>=2U){if(d[p]&0x80U)o->flags|=LEO_WIFI_SCAN_MFPC;if(d[p]&0x40U)o->flags|=LEO_WIFI_SCAN_MFPR;}
  }else if(v[at]==221U&&len>=4U&&d[0]==0&&d[1]==0x50U&&d[2]==0xf2U&&d[3]==1U)o->flags|=LEO_WIFI_SCAN_WPA1;
  next:
  at+=2U+len;left-=2U+len;
 }
 if(rsn)o->security=(o->akm&LEO_WIFI_AKM_PSK)&&(o->flags&LEO_WIFI_SCAN_CCMP)&&!(o->flags&LEO_WIFI_SCAN_MFPR)?LEO_WIFI_SECURITY_WPA2_PSK:LEO_WIFI_SECURITY_OTHER;
 else o->security=(o->flags&LEO_WIFI_SCAN_WPA1)||(v[16]&0x10U)?LEO_WIFI_SECURITY_OTHER:LEO_WIFI_SECURITY_OPEN;
}
static void scan_copy(const uint8_t *r,struct leo_wifi_scan_entry *v){
 uint32_t j,named=0;for(j=0;j<6U;j++)v->bssid[j]=r[8U+j];v->ssid_size=r[18];
 for(j=0;j<32U;j++){v->ssid[j]=j<v->ssid_size?r[19U+j]:0;named|=v->ssid[j];}
 if(!named)v->ssid_size=0; /* a hidden name is often sent as zeros */
 v->rssi=(int16_t)(r[78]|((uint16_t)r[79]<<8));v->chanspec=(uint16_t)(r[72]|((uint16_t)r[73]<<8));v->capability=(uint16_t)(r[16]|((uint16_t)r[17]<<8));
 v->channel=(r[81]&&r[88])?r[88]:r[72];scan_details(r,v);
}
/* leo_wifi_scan=1, 2: record by record. One that is not as it should be costs itself only; when its size cannot be trusted, the rest of this reply. */
static int scan_list_each(struct leo_wifi_session *s,const uint8_t *b,uint32_t total,uint32_t entries,struct leo_wifi_scan_entry *out,uint32_t cap,uint32_t *count){
 uint32_t i,n=0,offset=12U,size,ie,ielen,reason;const uint8_t *r;
 for(i=0;i<entries;i++,offset+=size){
  r=b+offset;if(offset>total||total-offset<124U||(size=load_le32(r+4))<124U||size>total-offset){
   if(entries-i>64U)entries=i+64U;for(;i<entries;i++)leo_wifi_scan_drop(s->why,LEO_WIFI_DROP_SIZE,0,0,0);break;
  }
  ie=r[116]|((uint32_t)r[117]<<8);ielen=load_le32(r+120);++s->why->records;++s->why->seen[s->scan_pass][r[72]<15U?r[72]:0];
  reason=load_le32(r)!=108U?LEO_WIFI_DROP_VERSION:r[18]>32U?LEO_WIFI_DROP_NAME:ielen&&(ie<124U||ie>size||ielen>size-ie)?LEO_WIFI_DROP_ELEMENTS:
   n>=cap?LEO_WIFI_DROP_FULL:0U;
  if(reason){leo_wifi_scan_drop(s->why,reason,r[72],(int16_t)(r[78]|((uint16_t)r[79]<<8)),ielen);continue;}
  scan_copy(r,&out[n++]);
 }
 *count=n;return 0;
}
static unsigned scan_security(const uint8_t *v){
'''),
    (C, '   v->security=(uint8_t)scan_security(b+offset);v->channel=(b[offset+81]&&b[offset+88])?b[offset+88]:b[offset+72];}\n',
     '   scan_details(b+offset,v);v->security=(uint8_t)scan_security(b+offset);v->channel=(b[offset+81]&&b[offset+88])?b[offset+88]:b[offset+72];}\n'),
    (C, ' if(total<12U||total>n)return -18;\n return scan_list(b,total,entries,out,cap,count);\n',
     ' if(s->scan_mode){++s->why->replies;return scan_list_each(s,b,total>n?n:total,entries,out,cap,count);}\n'
     ' if(total<12U||total>n)return -18;\n return scan_list(b,total,entries,out,cap,count);\n'),
    (C, '  e=session_events(s);if(e)return e;\n  if(!s->stats.association){e=session_integer(s,118,0);',
     '  e=session_events(s);if(e)return e;\n  if(!s->stats.association){e=session_region(s);if(e)return e;e=session_integer(s,118,0);'),
    (C, '  for(i=36;i<42;i++)b[i]=255;b[42]=2;for(i=44;i<60;i++)b[i]=255;\n  e=session_command(s,50,1,b,64);\n',
     '  for(i=36;i<42;i++)b[i]=255;b[42]=2;for(i=44;i<60;i++)b[i]=255;scan_dwell(s,b);\n  e=session_command(s,50,1,b,64);\n'),
    (C, '  for(i=50;i<56;i++)b[i]=255;b[56]=2;for(i=58;i<74;i++)b[i]=255;\n',
     '  for(i=50;i<56;i++)b[i]=255;b[56]=2;for(i=58;i<74;i++)b[i]=255;scan_dwell(s,b+14);\n'),
    (C, 'int leo_wifi_session_scan_request(struct leo_wifi_session *s,unsigned mode){\n',
     '''/* b = wl_scan_params. Pass 0: 3 probes in 80 ms per channel. Pass 1 only listens, 130 ms: a beacon comes every 102.4 ms. */
static void scan_dwell(const struct leo_wifi_session *s,uint8_t *b){
 if(!s->scan_mode)return;
 b[43]=(uint8_t)s->scan_pass;save_le32(b+44,3);save_le32(b+48,80);save_le32(b+52,130);
}
int leo_wifi_session_scan_request(struct leo_wifi_session *s,unsigned mode){
'''),
    (C, ' if(!entries)return 0;\n if(load_le32(b+8)!=108U||total<12U||total>n-4U)return -18;\n',
     ' if(s->why&&!s->scan_mode){++s->why->replies;s->why->records+=entries>64U?64U:entries;}\n'
     ' if(s->scan_mode){++s->why->replies;if(!entries)return 0;return load_le32(b+8)!=108U?-18:scan_list_each(s,b+4,total>n-4U?n-4U:total,entries,out,cap,count);}\n'
     ' if(!entries)return 0;\n if(load_le32(b+8)!=108U||total<12U||total>n-4U)return -18;\n'),
    # ---- controller ----
    (K, 'volatile uint32_t ios6leo_wifi_flow[7];\n', 'volatile uint32_t ios6leo_wifi_flow[7];\n'
     'struct leo_wifi_scan_why ios6leo_wifi_why; /* `wifi why`; written by the worker, read without a lock: numbers for a person */\n'),
    (K, ' uint64_t scanDeadline,scanNextFetch,nextRssi;\n',
     ' uint64_t scanDeadline,scanNextFetch,nextRssi;\n'
     ' /* leo_wifi_scan: scanPass 0 active, 1 listening; scanAt = when each row of the table was last heard */\n'
     ' uint32_t scanNew,scanPass,scanWaits;int scanError;bool scanHeard;uint64_t scanBegan,scanAt[LEO_WIFI_RUNTIME_SCAN_MAX];\n'),
    (K, '''  for(uint32_t i=1;i<scanCount;i++){
   leo_wifi_runtime_network v=scanTable[i];uint32_t k=i;
   while(k&&scanTable[k-1].rssi<v.rssi){scanTable[k]=scanTable[k-1];--k;}
   scanTable[k]=v;
  }
  scanPhase=0;scanResult=code;++scanGeneration;scanPublish=true;
 }
''', '''  for(uint32_t i=1;i<scanCount;i++){
   leo_wifi_runtime_network v=scanTable[i];uint64_t at=scanAt[i];uint32_t k=i;
   while(k&&scanTable[k-1].rssi<v.rssi){scanTable[k]=scanTable[k-1];scanAt[k]=scanAt[k-1];--k;}
   scanTable[k]=v;scanAt[k]=at;
  }
  if(code<=0){scanPhase=0;scanResult=code;} /* 1: the first pass is done, the second follows */
  ++scanGeneration;scanPublish=true;
  leo_wifi_scan_why &w=ios6leo_wifi_why;w.kept=scanCount;w.ms=(uint32_t)((now(this)-scanBegan)/1000000ULL);
  static uint32_t lines;
  if(code<=0&&lines<300U){
   ++lines;IOLog("BOOTWIFI scan mode=%u result=%d ms=%u passes=%u channels=%x replies=%u partial=%u records=%u kept=%u refused=%u/%d waited=%u "
    "dropped version=%u size=%u elements=%u name=%u full=%u old=%u\\n",(unsigned)scanNew,code,(unsigned)w.ms,(unsigned)w.passes,(unsigned)w.channels,
    (unsigned)w.replies,(unsigned)w.partial,(unsigned)w.records,(unsigned)w.kept,(unsigned)w.refused,(int)w.refused_status,(unsigned)w.waited,
    (unsigned)w.drops[1],(unsigned)w.drops[2],(unsigned)w.drops[3],(unsigned)w.drops[4],(unsigned)w.drops[5],(unsigned)w.drops[6]);
  }
 }
 /* A step was refused or answered with an error; the session itself is fine. */
 void scanRefused(int e){
  leo_wifi_session_stats s={};leo_wifi_scan_why &w=ios6leo_wifi_why;(void)leo_wifi_session_snapshot(session,&s,0);
  ++w.refused;w.refused_status=e==-19?s.cdc_status:(uint32_t)e;w.refused_command=s.last_cdc_command;scanError=e;
 }
 void scanForget(uint64_t t){
  uint32_t n=0;
  for(uint32_t i=0;i<scanCount;i++){
   if(t-scanAt[i]>30000000000ULL){leo_wifi_scan_drop(&ios6leo_wifi_why,LEO_WIFI_DROP_OLD,scanTable[i].channel,scanTable[i].rssi,scanTable[i].ies);continue;}
   if(n!=i){scanTable[n]=scanTable[i];scanAt[n]=scanAt[i];}
   ++n;
  }
  scanCount=n;
 }
 /* leo_wifi_scan=1, 2: this pass is over. Active, listening, and when neither got anything through, the plain WLC_SCAN. */
 void scanNextPass(){
  uint64_t t=now(this);
  scanForget(t);
  if(scanMode==2){scanFinish(scanHeard||!scanError?0:scanError);return;}
  if(!scanPass){scanPass=1;scanPhase=1;scanWaits=0;scanFinish(1);return;}
  if(scanError&&!scanHeard){scanMode=2;scanPhase=1;scanWaits=0;return;}
  scanFinish(0);
 }
 /* As scanStep, at most one exchange group per worker iteration. */
 void scanStepNew(){
  uint64_t t=now(this);leo_wifi_session_stats s={};int e;uint32_t n=0,state=4;leo_wifi_scan_why &w=ios6leo_wifi_why;
  if(scanPhase==1){
   if(scanWaits&&t<scanNextFetch)return;
   if(!scanPass&&!scanMode&&!scanWaits)scanCounters(t);
   leo_wifi_session_scan_plan(session,&w,scanNew,scanMode==2?0U:scanPass);
   e=leo_wifi_session_scan_request(session,scanMode==2?2U:0U);
   if(e==-19){ /* busy: the chip is looking for the saved network, or has just left one */
    scanRefused(e);
    if((int)w.refused_status!=-23&&++scanWaits<=8U){++w.waited; /* -23: it does not know this command */scanNextFetch=t+700000000ULL;return;}
   }
   if(e){scanError=e;scanNextPass();return;}
   ++w.passes;++w.starts;scanWaits=0;scanFetches=0;
   (void)leo_wifi_session_snapshot(session,&s,0);
   scanSeen=s.scan_generation;scanPhase=2;scanDeadline=t+12000000000ULL;scanNextFetch=t+1000000000ULL;return;
  }
  if(scanPhase!=2)return;
  (void)leo_wifi_session_snapshot(session,&s,0);
  if(scanMode==2){
   if(s.scan_pending&&t<scanDeadline)return;
   e=s.scan_pending?-2:leo_wifi_session_scan_results(session,scanScratch,LEO_WIFI_RUNTIME_SCAN_MAX,&n);
   if(e<0)scanRefused(e);else{scanMerge(n);scanHeard=true;}
   scanNextPass();return;
  }
  if(s.scan_generation==scanSeen&&t<scanNextFetch)return;
  scanSeen=s.scan_generation;++scanFetches;
  e=leo_wifi_session_iscan_results(session,scanScratch,LEO_WIFI_RUNTIME_SCAN_MAX,&n,&state);
  if(e<0){
   scanRefused(e);
   if(++scanWaits>4U||t>=scanDeadline)scanNextPass();else scanNextFetch=t+300000000ULL;
   return;
  }
  scanMerge(n);if(n||!state)scanHeard=true;
  if(t>=scanDeadline||scanFetches>=24U||(state!=1U&&state!=2U)){if(state){scanError=state==3U?-3:state>3U?-4:-2;++w.refused;w.refused_status=state;w.refused_command=0;}scanNextPass();return;}
  if(state==2U){scanNextFetch=t+400000000ULL;return;}
  ++w.partial;e=leo_wifi_session_scan_request(session,1); /* more is waiting in the chip */
  if(e){scanRefused(e);if(++scanWaits>4U)scanNextPass();else scanNextFetch=t+300000000ULL;return;}
  ++w.resumes;(void)leo_wifi_session_snapshot(session,&s,0);scanSeen=s.scan_generation;scanNextFetch=t+300000000ULL;
 }
 /* New counters; what was learnt about the country stays. */
 void scanCounters(uint64_t t){
  leo_wifi_scan_why &w=ios6leo_wifi_why,old=w;bzero(&w,sizeof(w));w.mode=scanNew;w.channels=old.channels;w.channels_result=old.channels_result;
  bcopy(old.country,w.country,4);w.country_result=old.country_result;w.country_set=old.country_set;w.country_set_result=old.country_set_result;
  scanBegan=t;scanError=0;scanHeard=false;
 }
'''),
    (K, '     slot=0;for(uint32_t k=1;k<scanCount;k++)if(scanTable[k].rssi<scanTable[slot].rssi)slot=k;\n     if(scanTable[slot].rssi>=e.rssi)continue;\n    }\n   }\n   leo_wifi_runtime_network &v=scanTable[slot];bzero(&v,sizeof(v));\n',
     '     slot=0;for(uint32_t k=1;k<scanCount;k++)if(scanTable[k].rssi<scanTable[slot].rssi)slot=k;\n     leo_wifi_scan_drop(&ios6leo_wifi_why,LEO_WIFI_DROP_FULL,e.channel,e.rssi,e.ies);\n     if(scanTable[slot].rssi>=e.rssi)continue;\n    }\n   }\n'
     '   leo_wifi_runtime_network &v=scanTable[slot];\n'
     '   if(scanNew&&!e.ssid_size&&v.ssid_length&&!bcmp(v.bssid,e.bssid,6)){v.rssi=e.rssi;scanAt[slot]=now(this);continue;} /* a beacon without the name we know */\n'
     '   bzero(&v,sizeof(v));scanAt[slot]=now(this);v.ies=e.ies;v.akm=e.akm;v.flags=e.flags;\n'),
    (K, '    if(scanCount<LEO_WIFI_RUNTIME_SCAN_MAX)++scanCount;\n',
     '    if(scanCount<LEO_WIFI_RUNTIME_SCAN_MAX){bzero(&scanTable[scanCount],sizeof(scanTable[0]));++scanCount;}\n'),
    (K, '  uint64_t t=now(this);leo_wifi_session_stats s={};int e;uint32_t n=0,state=4;\n  if(scanPhase==1){\n   scanCount=0;scanFetches=0;scanMode=0;\n',
     '  if(scanNew){scanStepNew();return;}\n'
     '  uint64_t t=now(this);leo_wifi_session_stats s={};int e;uint32_t n=0,state=4;\n  if(scanPhase==1){\n   scanCounters(t);ios6leo_wifi_why.passes=1;leo_wifi_session_scan_plan(session,&ios6leo_wifi_why,0U,0U);\n   scanCount=0;scanFetches=0;scanMode=0;\n'),
    (K, '  if((r&LEO_WIFI_RUNTIME_PENDING_SCAN)&&!scanPhase)scanPhase=1;\n',
     '  if((r&LEO_WIFI_RUNTIME_PENDING_SCAN)&&!scanPhase){scanPhase=1;scanPass=scanMode=scanWaits=0;}\n'),
    (K, '    result=leo_wifi_session_join(session,configuration.ssid,configuration.ssid_length,\n',
     '''    if(scanNew){
     int tkip=0;leo_wifi_session_scan_plan(session,&ios6leo_wifi_why,scanNew,0U);
     for(uint32_t i=0;i<scanCount;i++)if(scanTable[i].ssid_length==configuration.ssid_length&&!bcmp(scanTable[i].ssid,configuration.ssid,configuration.ssid_length)&&(scanTable[i].flags&LEO_WIFI_SCAN_TKIP_GROUP))tkip=1;
     leo_wifi_session_group_tkip(session,tkip);
    }
    result=leo_wifi_session_join(session,configuration.ssid,configuration.ssid_length,
'''),
    (K, '  int fast=0;(void)PE_parse_boot_argn("leo_wifi_fast",&fast,sizeof(fast));if(fast<0||fast>3)fast=0;\n',
     '  int fast=0;(void)PE_parse_boot_argn("leo_wifi_fast",&fast,sizeof(fast));if(fast<0||fast>3)fast=0;\n'
     '  int scanWish=0;(void)PE_parse_boot_argn("leo_wifi_scan",&scanWish,sizeof(scanWish));scanNew=scanWish==1||scanWish==2?(uint32_t)scanWish:0U;\n'
     '  bzero(&ios6leo_wifi_why,sizeof(ios6leo_wifi_why));ios6leo_wifi_why.mode=scanNew;ios6leo_wifi_why.channels_result=ios6leo_wifi_why.country_result=1;\n'),
    (K, '  scanResult=rssi=lastFault=0;configResult=LEO_WIFI_CONFIG_NONE;\n',
     '  scanResult=rssi=lastFault=0;configResult=LEO_WIFI_CONFIG_NONE;\n  scanNew=scanPass=scanWaits=0;scanError=0;scanHeard=false;scanBegan=0;bzero(scanAt,sizeof(scanAt));\n'),
    # ---- monitor ----
    (U, '#include "leo_wifi_runtime.h"\n', '#include "leo_wifi_runtime.h"\n#include "leo_wifi_sdio.h"\n'),
    (U, 'static void wifi_table(void)\n{\n', '''extern "C" struct leo_wifi_scan_why ios6leo_wifi_why; /* IOS6LeoWiFiController.cpp */
/* Read only, no names, no addresses: can be sent to anybody. */
static void wifi_why(void)
{
 static const char *const reasons[7]={"-","version","size","elements","name length","table full","not heard for 30 s"};
 struct leo_wifi_scan_why w=ios6leo_wifi_why;uint32_t count=0,generation=0;
 usb_printf("scan mode=%u: %u ms, passes=%u, waited=%u, refused=%u (command %u status %d)\\n",(unsigned)w.mode,(unsigned)w.ms,(unsigned)w.passes,
  (unsigned)w.waited,(unsigned)w.refused,(unsigned)w.refused_command,(int)w.refused_status);
 usb_printf(" country \\"%s\\" (%d) set DE=%u (%d), channels (%d):",w.country,w.country_result,(unsigned)w.country_set,w.country_set_result,w.channels_result);
 for(unsigned i=1;i<15U;i++)if(w.channels&(1U<<i))usb_printf(" %u",i);
 usb_printf("\\n replies=%u partial=%u continued=%u records=%u kept=%u\\n",(unsigned)w.replies,(unsigned)w.partial,(unsigned)w.resumes,(unsigned)w.records,(unsigned)w.kept);
 for(unsigned p=0;p<2U;p++){
  usb_printf(p?" heard listening, channel:records":" heard after probes, channel:records");
  for(unsigned i=0;i<15U;i++)if(w.seen[p][i])usb_printf(" %u:%u",i,(unsigned)w.seen[p][i]);
  usb_printf("\\n");
 }
 for(unsigned i=1;i<7U;i++)if(w.drops[i])usb_printf(" dropped %u: %s\\n",(unsigned)w.drops[i],reasons[i]);
 for(uint32_t i=w.last>8U?w.last-8U:0U;i!=w.last;i++)usb_printf("  - %s ch=%u rssi=%d elements=%u bytes\\n",reasons[w.drop[i&7U].reason<7U?w.drop[i&7U].reason:0U],
  (unsigned)w.drop[i&7U].channel,(int)w.drop[i&7U].rssi,(unsigned)w.drop[i&7U].ies);
 (void)leo_wifi_runtime_get_networks(wifiTable,LEO_WIFI_RUNTIME_SCAN_MAX,&count,&generation);
 usb_printf(" list %u: # CH RSSI type key-kinds flags element-bytes, on the page\\n",(unsigned)generation);
 for(uint32_t i=0;i<count;i++){
  const struct leo_wifi_runtime_network *n=&wifiTable[i];uint32_t same=0;
  for(;same<i;same++){
   uint32_t k=0;if(wifiTable[same].ssid_length!=n->ssid_length)continue;
   while(k<n->ssid_length&&k<32U&&wifiTable[same].ssid[k]==n->ssid[k])k++;
   if(k==n->ssid_length)break;
  }
  usb_printf("  %2u %2u %4d %-5s %02x %02x %4u ",(unsigned)i,(unsigned)n->channel,(int)n->rssi,wifi_security(n->security),(unsigned)n->akm,(unsigned)n->flags,(unsigned)n->ies);
  if(!n->ssid_length)usb_printf("not shown: no name\\n");else if(same<i)usb_printf("same name as %u\\n",(unsigned)same);
  else usb_printf(n->security==LEO_WIFI_SECURITY_OTHER?"shown, not supported\\n":"shown\\n");
 }
}
static void wifi_table(void)
{
'''),
    (U, ' }else if(word(rest,"list",&arg))wifi_table();\n', ' }else if(word(rest,"list",&arg))wifi_table();\n else if(word(rest,"why",&arg))wifi_why();\n'),
    (U, 'usage: wifi | wifi scan | wifi list | wifi join', 'usage: wifi | wifi scan | wifi list | wifi why | wifi join'),
]


def build(folder, undo=False):
    texts = {}
    for name, old, new in reversed(EDITS) if undo else EDITS:
        if name not in texts:
            with open(folder + '\\' + name, 'rb') as f:
                texts[name] = f.read()
        nl = b'\n'                                                  # the files have both line ends; take the one of this place
        if texts[name].count((new if undo else old).encode()) != 1:
            nl = b'\r\n'
        a, b = (t.encode().replace(b'\n', nl) for t in ((new, old) if undo else (old, new)))
        if texts[name].count(a) != 1:
            sys.exit('NOTHING WRITTEN: a place in %s was found %d times: %r' % (name, texts[name].count(a), a[:100]))
        texts[name] = texts[name].replace(a, b)
    return texts


def main():
    a, folder = sys.argv[1:], A
    if a[:1] == ['at']:
        folder, a = a[1], a[2:]
    mode = a[0] if a else 'check'
    if mode not in ('check', 'write', 'undo'):
        sys.exit(__doc__)
    texts = build(folder, mode == 'undo')
    if mode == 'check':
        return print('OK, all', len(EDITS), 'places found; nothing written')
    if folder == A and os.path.exists(W + r'\out\BUILD.lock') and a[1:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
    for name, t in texts.items():
        with open(folder + '\\' + name, 'wb') as f:
            f.write(t)
    print('UNDONE' if mode == 'undo' else 'WRITTEN')


if __name__ == '__main__':
    main()
