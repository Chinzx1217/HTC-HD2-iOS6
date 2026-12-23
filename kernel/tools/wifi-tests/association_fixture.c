#define WIFI_SESSION_NO_MAIN
#include "session_fixture.c"
#undef main
static unsigned commands[32],command_n,security_mode,reject_sup,bad_result,wrong_ssid,wrong_bssid,fail_step,step_n;
static uint8_t pmk[32];
static unsigned firmware_auth_status=6;
static void netput(uint8_t *b,uint32_t v,unsigned n){for(unsigned i=0;i<n;i++)b[i]=(uint8_t)(v>>(8U*(n-i-1U)));}
static int associate_reply(const uint8_t *b,unsigned len){
 uint32_t cmd=le(b+12),flags=le(b+20),cap=le(b+16);uint8_t out[1500]={0};unsigned size=0;(void)len;
 if(++step_n==fail_step){store32(out+12,0xffffffe9U);store32(out,cmd);store32(out+8,flags|1U);wire_frame(0,out,16);return 1;}
 if(cmd==25U){store32(out,3);memcpy(out+4,wrong_ssid?"old":"lab",3);size=36;}
 else if(cmd==23U){out[0]=2;out[5]=wrong_bssid?8:9;size=6;}
 else if(cmd==262U&&!strcmp((const char*)b+28,"sup_auth_status")){assert(cap==16U);store32(out,firmware_auth_status);size=4;}
 else if(cmd==262U){assert(!strcmp((const char*)b+28,"event_msgs"));out[15]=0x80;size=16;}
 else if(cmd==263U){
  if(!strcmp((const char*)b+28,"event_msgs")){assert(cap==27U&&b[54]==0x80);for(unsigned i=0;i<7;i++){unsigned events[]={0,5,6,11,12,16,46};assert(b[39+events[i]/8]&(1U<<(events[i]%8)));}assert(b[42]&4U);}
  else {assert(!strcmp((const char*)b+28,"sup_wpa"));assert(cap==12U&&le(b+36)==(security_mode==2U?1U:0U));if(reject_sup){store32(out+12,0xffffffe9U);store32(out,cmd);store32(out+8,flags|1U);wire_frame(0,out,16);return 1;}}
 }else if(cmd==268U){assert(security_mode==2U&&cap==68U&&b[28]==64U&&b[29]==0&&b[30]==1U&&b[31]==0);const char *hex="0123456789abcdef";for(unsigned i=0;i<32;i++){assert(b[32+i*2]==hex[pmk[i]>>4]);assert(b[33+i*2]==hex[pmk[i]&15]);}}
 else if(cmd==26U){assert(cap==36U&&le(b+28)==3U&&!memcmp(b+32,"lab",3));}
 else if(cmd==20U){assert(cap==4&&le(b+28)==1);}
 else if(cmd==118U||cmd==22U){assert(cap==4&&!le(b+28));}
 else if(cmd==165U){assert(cap==4&&le(b+28)==(security_mode==2?128U:0U));}
 else if(cmd==134U){assert(cap==4&&le(b+28)==(security_mode==2?4U:0U));}
 else if(cmd==50U){assert(cap==64U);for(unsigned i=36;i<42;i++)assert(b[28+i]==255);assert(b[70]==2&&b[71]==0);for(unsigned i=44;i<60;i++)assert(b[28+i]==255);assert(le(b+88)==0);}
 else if(cmd==51U){assert(cap==1500U&&le(b+28)==1500U);store32(out,136);store32(out+4,108);store32(out+8,bad_result==1U?0xffffffffU:1U);store32(out+12,108);store32(out+16,124);out[20]=2;out[25]=9;out[30]=3;memcpy(out+31,"lab",3);out[90]=0xce;out[91]=0xff;if(bad_result==2U){out[128]=123;store32(out+132,1000);}size=136;}
 else assert(cmd==2U||cmd==3U);
 assert(command_n<32);commands[command_n++]=cmd;
 uint8_t reply[1536]={0};store32(reply,cmd);store32(reply+4,size);store32(reply+8,flags);memcpy(reply+16,out,size);wire_frame(0,reply,16+size);return 1;
}
static void event(unsigned type,unsigned status,unsigned flags){uint8_t b[74]={0};b[0]=0x10;uint8_t *e=b+4;netput(e+12,0x886c,2);netput(e+14,0x8001,2);e[20]=0x10;e[21]=0x18;netput(e+22,1,2);netput(e+24,1,2);netput(e+26,flags,2);netput(e+28,type,4);netput(e+32,status,4);e[48]=2;e[53]=9;wire_frame(1,b,sizeof(b));poll_ok(1);}
static struct leo_wifi_session_stats state(void){struct leo_wifi_session_stats st;leo_wifi_session_snapshot(live,&st,0);return st;}
int main(int argc,char **argv){assert(argc==2);open_live();bf_live_reply=associate_reply;for(unsigned i=0;i<32;i++)pmk[i]=(uint8_t)(i*7U);security_mode=1;
 if(!strcmp(argv[1],"transport")){bf_mode=11;assert(leo_wifi_session_join(live,(const uint8_t*)"lab",3,1,0)<0);assert(state().fault&&!state().link_up&&!state().association&&!leo_wifi_session_ready(live,received));close_live();return 0;}
 if(!strcmp(argv[1],"faultsteps")){for(unsigned j=2;j<=12;j++){security_mode=2;fail_step=j;step_n=command_n=0;int r=leo_wifi_session_join(live,(const uint8_t*)"lab",3,2,pmk);assert(r==-19&&!state().association&&!state().link_up&&state().association_result==-19&&state().association_cdc_status==0xffffffe9U);close_live();if(j<12){open_live();bf_live_reply=associate_reply;}}return 0;}
 if(!strcmp(argv[1],"invalid")){unsigned before=bf_command_count;assert(leo_wifi_session_join(live,0,0,1,0)<0);assert(leo_wifi_session_join(live,(const uint8_t*)"lab",33,1,0)<0);assert(leo_wifi_session_join(live,(const uint8_t*)"lab",3,2,0)<0);assert(leo_wifi_session_join(live,(const uint8_t*)"lab",3,3,0)<0);assert(before==bf_command_count);close_live();return 0;}
 if(!strcmp(argv[1],"scan")||!strcmp(argv[1],"badscan")||!strcmp(argv[1],"badie")||!strcmp(argv[1],"truncated")){assert(leo_wifi_session_scan(live)==0&&state().scan_pending);event(26,0,0);assert(!state().scan_pending&&state().scan_generation==1);struct leo_wifi_scan_entry entries[2];uint32_t count;bad_result=!strcmp(argv[1],"badscan")?1U:(!strcmp(argv[1],"badie")?2U:0U);int r=leo_wifi_session_scan_results(live,entries,!strcmp(argv[1],"truncated")?0U:2U,&count);if(bad_result)assert(r<0);else if(!strcmp(argv[1],"truncated"))assert(r==1&&count==0);else{assert(!r&&count==1&&entries[0].ssid_size==3&&!memcmp(entries[0].ssid,"lab",3)&&entries[0].rssi==-50);}close_live();return 0;}
 if(!strcmp(argv[1],"reconnect")||!strcmp(argv[1],"wpa")||!strcmp(argv[1],"unsupported")||!strcmp(argv[1],"keyfail"))security_mode=2;
 reject_sup=!strcmp(argv[1],"unsupported");int r=leo_wifi_session_join(live,(const uint8_t*)"lab",3,security_mode,security_mode==2?pmk:0);
 if(reject_sup){assert(r==-19&&!state().link_up&&!state().association);for(unsigned i=0;i<command_n;i++)assert(commands[i]!=26U&&commands[i]!=268U);assert(commands[command_n-1]==3U);close_live();return 0;}
 assert(!r&&state().association&&!state().link_up&&state().security==security_mode);
 if(!strcmp(argv[1],"timeout")){S.ns+=31000000000ULL;poll_ok(1);assert(!state().association&&!state().link_up&&state().association_status==2);close_live();return 0;}
 wrong_bssid=!strcmp(argv[1],"wrongbssid");wrong_ssid=!strcmp(argv[1],"wrongssid");event(16,0,1);assert(!state().link_up);event(0,0,0);
 if(wrong_bssid){assert(!state().link_up);wrong_bssid=0;poll_ok(1);assert(state().link_up);close_live();return 0;}
 if(wrong_ssid){assert(!state().link_up);wrong_ssid=0;poll_ok(1);assert(state().link_up);close_live();return 0;}
 if(security_mode==2){assert(!state().link_up);event(46,!strcmp(argv[1],"keyfail")?7:6,0);}
 if(!strcmp(argv[1],"keyfail"))assert(!state().link_up&&!state().association);
 else {assert(state().link_up&&state().link_generation==1);
 if(!strcmp(argv[1],"reconnect")){security_mode=1;command_n=0;assert(leo_wifi_session_join(live,(const uint8_t*)"lab",3,1,0)==0&&!state().link_up&&!state().raw_link);assert(state().association_attempt==2);event(16,0,1);assert(!state().link_up);event(0,0,0);assert(state().link_up);close_live();return 0;}
 event(12,0,0);assert(!state().link_up&&state().link_generation==2);}
 assert(leo_wifi_session_disconnect(live)==0&&!state().association&&!state().link_up);close_live();return 0;
}
