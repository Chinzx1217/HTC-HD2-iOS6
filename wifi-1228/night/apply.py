"""apply.py [check | write [my-lock] | undo [my-lock]]   leo_wifi_night=1 or 2: the radio sleeps in the dark, see leo_wifi_night.h. For the build after B27,
before or after quiet\\apply.py. Without the boot word nothing changes. Try 1 first, 2 only when 1 was good on the phone.
- the power save mode (link kept in the dark) is read back; refused or not taken: two more tries, five seconds apart, each with a line in the log
- everything that talks to the chip wakes its clock first (session_awake), so no way can forget it
- while the radio is off its state is "starting", as in the seconds after waking, so that no switch shows "off" """
import importlib.util
import os
import sys

sys.dont_write_bytecode = True
_h = os.path.dirname(os.path.abspath(__file__))
_s = importlib.util.spec_from_file_location('patch_tool', os.path.dirname(os.path.dirname(_h)) + r'\wheel\apply.py')
_t = importlib.util.module_from_spec(_s)
_s.loader.exec_module(_t)
C, S, SH = _t.A + 'IOS6LeoWiFiController.cpp', _t.A + 'leo_wifi_sdio.c', _t.A + 'leo_wifi_sdio.h'
EDITS = [
    (C, 'volatile int ios6leo_wifi_calm; /*', '#include "leo_wifi_night.h"\nstatic int leoWifiNight; /* boot word leo_wifi_night=1 or 2, leo_wifi_night.h */\nvolatile int ios6leo_wifi_calm; /*'),
    (C, ' leo_wifi_lock lockState;int lockOn; /*', ' leo_wifi_night nightState;bool nightOff; /* worker thread only; nightOff: the radio is off until the screen lights */\n leo_wifi_lock lockState;int lockOn; /*'),
    (C, 'bzero(&lockState,sizeof(lockState));lockOn=0;\n', 'bzero(&lockState,sizeof(lockState));lockOn=0;bzero(&nightState,sizeof(nightState));nightOff=false;\n'),
    # one session
    (C, '   dark=nowDark;\n', '   if(dark!=nowDark){nightState.next=0;nightState.tries=0;}\n   dark=nowDark;\n'),
    (C, '   int polled=0;\n   if(!stats.fault){uint64_t before', '''   int polled=0,night=0;
   if(leoWifiNight>0&&!stats.fault)night=leo_wifi_night_step(&nightState,now(this),dark,!stats.link_up&&!stats.association&&!stats.scan_pending&&!stats.hold&&
    !scanPhase&&!forceJoin&&!forceDisconnect&&(!joinEnabled||(lockOn&&lockState.left)),leoWifiAlwaysWish!=0||ios6leo_sb_cable_now()==1U||lockState.stay);
   if(night){
    uint32_t clock=0;static uint32_t lines;int slept=leo_wifi_session_sleep(session,&clock);result=slept<0?slept:0;
    if(slept&&lines<100U){++lines;IOLog("BOOTWIFI night: clock of the chip let go, result %d, register %x\\n",slept,(unsigned)clock);}
   }else if(!stats.fault){uint64_t before'''),
    (C, '   if(result>=0){int qualified=', '   if(result>=0&&!night){int qualified='),
    (C, '   if(result>=0&&!stats.fault){\n    if(scanPhase)scanStep();\n', '   if(result>=0&&!stats.fault&&!night){\n    if(scanPhase)scanStep();\n'),
    (C, '    else if((dark!=saving||(savingLeft&&!dark))&&!scanPhase){\n', '    else if((dark!=saving||(savingLeft&&!dark))&&!scanPhase&&(leoWifiNight<=0||now(this)>=nightState.next)){\n'),
    (C, '     if(power&&power!=-19)result=power;\n     if(!dark)savingLeft=false;else if(!power)savingLeft=true;\n     saving=dark;\n',
        '''     if(power&&power!=-19)result=power;
     if(!dark)savingLeft=false;else if(!power)savingLeft=true;
     bool done=true;
     if(leoWifiNight>0&&(!power||power==-19)){
      uint32_t is=99U,want=dark?2U:normalPower;static uint32_t lines;int back=leo_wifi_session_power_mode(session,&is);
      if(back&&back!=-19)result=back;
      else{
       done=leo_wifi_night_power(&nightState,now(this),!power&&!back&&is==want)!=0;
       if(lines<100U){++lines;IOLog("BOOTWIFI night: power save %u asked, result %d, the chip says %u (%d), failed before %u\\n",(unsigned)want,power,(unsigned)is,back,(unsigned)nightState.tries);}
      }
     }
     if(done)saving=dark;
'''),
    (C, '   /* Never hold backendLock across ifnet reentry/callouts. Real event+SSID+\n',
        '   if(night==LEO_NIGHT_OFF&&leoWifiNight>=2){nightOff=true;IOLog("BOOTWIFI night: radio off until the screen lights\\n");break;}\n'
        '   /* Never hold backendLock across ifnet reentry/callouts. Real event+SSID+\n'),
    # between two sessions
    (C, '  (void)PE_parse_boot_argn("leo_wifi_lock",&lockOn,sizeof(lockOn));', '  (void)PE_parse_boot_argn("leo_wifi_night",&leoWifiNight,sizeof(leoWifiNight));\n  (void)PE_parse_boot_argn("leo_wifi_lock",&lockOn,sizeof(lockOn));'),
    (C, 'woken=darkBefore&&!nowDark;darkBefore=nowDark;\n', '''woken=darkBefore&&!nowDark;darkBefore=nowDark;
   const bool morning=nightOff;
   if(nightOff){ /* joinEnabled still says whether there is a network to go back to */
    if(nowDark&&!forceJoin&&!scanPhase){forceDisconnect=false;publishRuntime(LEO_WIFI_RUNTIME_STARTING,0);IOSleep(250);continue;}
    if(joinEnabled)forceJoin=true; /* before a search that waits */
    nightOff=false;IOLog("BOOTWIFI night: radio on again\\n");
   }
'''),
    (C, '   if(!joinEnabled&&!scanPhase){\n', '   if(!joinEnabled&&!scanPhase&&!morning){\n'),
    (C, ':LEO_WIFI_RUNTIME_OFF,0);IOSleep(100);continue;\n', ':LEO_WIFI_RUNTIME_OFF,0);IOSleep(leoWifiNight>0&&nowDark?250:100);continue;\n'),
    (C, '   joinEnabled=false;forceJoin=forceDisconnect=false;\n   publishRuntime(lastFault?',
        '   if(nightOff){forceJoin=forceDisconnect=false;publishRuntime(LEO_WIFI_RUNTIME_STARTING,0);continue;}\n'
        '   joinEnabled=false;forceJoin=forceDisconnect=false;\n   publishRuntime(lastFault?'),
    # the chip
    (S, ' uint32_t rx_limit;struct ethernet_slot tx[', ' uint32_t asleep; /* leo_wifi_night */\n uint32_t rx_limit;struct ethernet_slot tx['),
    (S, 'uint32_t leo_wifi_session_size(void){', '''/* leo_wifi_night: the clock request of the chip, 0x1000e of function 1. 0 = it may stop its fast clock; 0x10 = asked for, both upper bits set =
 * there; |2 = held, as after the start (runtime_boot). dhdsdio_htclk of the published driver does the same. Between begin and result. */
static int session_awake(struct leo_wifi_session *s){
 uint8_t v=0;unsigned n;int e;
 if(!s->asleep)return 0;
 e=put(&s->p,1,0x1000e,0x10);if(e)return e;
 for(n=0;n<1000U;n++){
  e=get(&s->p,1,0x1000e,&v);if(e)return e;
  if((v&0xc0U)==0xc0U){e=put(&s->p,1,0x1000e,(uint8_t)(v|2U));if(!e)s->asleep=0;return e;}
  e=delay(&s->p,1000U);if(e)return e;
 }
 return -2;
}
/* 1 = done now, 0 = it slept already */
int leo_wifi_session_sleep(struct leo_wifi_session *s,uint32_t *clock){
 uint8_t v=0;int e;
 if(!session_active(s)||!clock||s->stats.association||s->stats.scan_pending)return -1;
 if(s->asleep)return 0;
 session_begin(s,1000000U);s->asleep=1;
 e=put(&s->p,1,0x1000e,0);if(!e)e=get(&s->p,1,0x1000e,&v);
 *clock=v;e=session_result(s,e);return e?e:1;
}
uint32_t leo_wifi_session_size(void){'''),
    (S, ' session_begin(s,us);\n while(work<maximum){\n', ' session_begin(s,us);\n e=session_awake(s);if(e)return session_result(s,e);\n while(work<maximum){\n'),
    (S, ' session_begin(s,us);\n for(n=0;n<2000U;n++){\n', ' session_begin(s,us);\n e=session_awake(s);if(e)return session_result(s,e);\n for(n=0;n<2000U;n++){\n'),
    (S, ' session_begin(s,2000000U);\n for(n=0;n<64U;n++){\n', ' session_begin(s,2000000U);\n e=session_awake(s);if(e)return session_result(s,e);\n for(n=0;n<64U;n++){\n'),
    (S, ' if(s->stats.active){\n  association_clear(s);s->stats.scan_pending=0;s->stats.enabled=0;',
        ' if(s->stats.active){\n  if(s->asleep){session_begin(s,1000000U);(void)session_awake(s);s->p.runtime_active=0;}\n  association_clear(s);s->stats.scan_pending=0;s->stats.enabled=0;'),
    (S, 'void leo_wifi_session_scan_plan(struct leo_wifi_session *s,', '''/* WLC_GET_PM: 0 none, 1 the most, 2 fast */
int leo_wifi_session_power_mode(struct leo_wifi_session *s,uint32_t *mode){
 uint8_t b[4]={0,0,0,0};uint32_t n=0;int e;
 if(!session_active(s)||!mode)return -1;
 e=leo_wifi_session_ioctl(s,85,0,b,4,&n,2000000U);if(e)return e;
 if(n<4U)return -19;
 *mode=load_le32(b);return 0;
}
void leo_wifi_session_scan_plan(struct leo_wifi_session *s,'''),
    (SH, 'int leo_wifi_session_scan(struct leo_wifi_session *);\n', 'int leo_wifi_session_power_mode(struct leo_wifi_session *,uint32_t *mode);\n'
         'int leo_wifi_session_sleep(struct leo_wifi_session *,uint32_t *clock); /* leo_wifi_night; the next call that needs the chip wakes it */\n'
         'int leo_wifi_session_scan(struct leo_wifi_session *);\n'),
]
_t.H, _t.NEW, _t.MARK, _t.EDITS = _h, ['leo_wifi_night.h'], (C, b'leo_wifi_night.h'), EDITS
build = _t.build
if __name__ == '__main__':
    _t.main()
