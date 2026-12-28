"""apply.py [check | write [my-lock] | undo [my-lock]]   leo_wifi_quiet=1: no needless search for networks while joined. For the build after B27;
the tree must have calm\\ (B27) and scan\\ (leo_wifi_light). Without the boot word nothing changes.
- who may search while joined, and when: leo_wifi_quiet.h. A search that is left out answers with the list there is, one short line in the log
- while joined the chip goes back to our own channel for 250 ms after every channel (home_time in wlioctl.h), so data goes on; asked for results
  once a second instead of every 0.4 s; 15 s at most instead of 12"""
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
    (C, 'static int leoWifiLight; /*', '#include "leo_wifi_quiet.h"\n'
        'extern "C" void ios6leo_touch_stats(uint32_t out[8]); /* IOS7LeoHIDTouch.cpp */\nextern "C" void proc_selfname(char *buf,int size);\n'
        'static int leoWifiQuiet; /* boot word leo_wifi_quiet=1, leo_wifi_quiet.h; the two lines below: worker only */\n'
        'static leo_wifi_quiet quietState;static uint32_t quietWho,quietLines;\nstatic int leoWifiLight; /*'),
    (C, 'static volatile UInt32 runtimeRssiWanted;\n', 'static volatile UInt32 runtimeRssiWanted;\nstatic volatile UInt32 runtimeScanWho; /* leo_wifi_quiet.h: who asked last */\n'),
    (C, 'if((r&LEO_WIFI_RUNTIME_PENDING_SCAN)&&!scanPhase){scanPhase=1;',
        'if(r&LEO_WIFI_RUNTIME_PENDING_SCAN){quietWho=runtimeScanWho;runtimeScanWho=0;}\n  if((r&LEO_WIFI_RUNTIME_PENDING_SCAN)&&!scanPhase){scanPhase=1;'),
    (C, '   if(!scanPass&&!scanMode&&!scanWaits)scanCounters(t);\n',
        '   if(leoWifiQuiet==1&&!scanPass&&!scanMode&&!scanWaits){\n'
        '    (void)leo_wifi_session_snapshot(session,&s,0);int may=leo_wifi_quiet_ask(&quietState,t,s.link_up!=0,scanCount!=0,quietWho);\n'
        '    if(may==LEO_QUIET_WAIT)return;\n'
        '    if(may==LEO_QUIET_NO){\n'
        '     scanPhase=0;scanResult=0;++scanGeneration;scanPublish=true;\n'
        '     if(quietLines<100U){++quietLines;IOLog("BOOTWIFI search left out: joined, asked by %u\\n",(unsigned)quietWho);}\n'
        '     return;\n'
        '    }\n'
        '   }\n'
        '   if(!scanPass&&!scanMode&&!scanWaits)scanCounters(t);\n'),
    (C, 'scanSeen=s.scan_generation;scanPhase=2;scanDeadline=t+12000000000ULL;', 'scanSeen=s.scan_generation;scanPhase=2;scanDeadline=t+(leoWifiQuiet==1&&s.link_up?15000000000ULL:12000000000ULL);'),
    (C, '  if(state==2U){scanNextFetch=t+400000000ULL;return;}\n', '  if(state==2U){scanNextFetch=t+(leoWifiQuiet==1&&s.link_up?1000000000ULL:400000000ULL);return;}\n'),
    (C, '   (void)PE_parse_boot_argn("leo_wifi_light",&leoWifiLight,sizeof(leoWifiLight));\n',
        '   (void)PE_parse_boot_argn("leo_wifi_light",&leoWifiLight,sizeof(leoWifiLight));\n'
        '   (void)PE_parse_boot_argn("leo_wifi_quiet",&leoWifiQuiet,sizeof(leoWifiQuiet));if(!result)leo_wifi_session_home(session,leoWifiQuiet==1?250U:0U);\n'),
    (C, '   forgetStep();\n   bool nowDark=ios6leo_display_is_dark()!=0;\n   if(dark&&!nowDark)',
        '   forgetStep();\n   if(leoWifiQuiet==1){uint32_t touch[8]={0};ios6leo_touch_stats(touch);leo_wifi_quiet_touch(&quietState,now(this),touch[3]+touch[4]+touch[5],(touch[7]>>25)&1U);}\n'
        '   bool nowDark=ios6leo_display_is_dark()!=0;\n   if(dark&&!nowDark)'),
    (C, '  if(command->isEqualTo("scan"))result=leo_wifi_runtime_scan();\n',
        '  if(command->isEqualTo("scan")){\n'
        '   char who[17];bzero(who,sizeof(who));proc_selfname(who,sizeof(who));\n'
        '   runtimeScanWho=!strncmp(who,"Preferences",sizeof(who))?LEO_QUIET_PAGE:!strncmp(who,"locationd",sizeof(who))?LEO_QUIET_PLACE:LEO_QUIET_OTHER;\n'
        '   result=leo_wifi_runtime_scan();\n'
        '  }\n'),
    (S, 'region_done,group_tkip;\n', 'region_done,group_tkip,home_ms;\n'),
    (S, 'save_le32(b+48,80);save_le32(b+52,130);\n', 'save_le32(b+48,80);save_le32(b+52,130);\n if(s->home_ms&&s->stats.association)save_le32(b+56,s->home_ms); /* back on our channel after every channel */\n'),
    (S, 'void leo_wifi_session_group_tkip(struct leo_wifi_session *s,int on){', 'void leo_wifi_session_home(struct leo_wifi_session *s,uint32_t ms){if(session_valid(s))s->home_ms=ms;}\nvoid leo_wifi_session_group_tkip(struct leo_wifi_session *s,int on){'),
    (SH, 'int leo_wifi_session_power_save(struct leo_wifi_session *,int on,uint32_t *saved);\n', 'int leo_wifi_session_power_save(struct leo_wifi_session *,int on,uint32_t *saved);\nvoid leo_wifi_session_home(struct leo_wifi_session *,uint32_t ms); /* leo_wifi_quiet=1; 0 = the chip\'s own pause */\n'),
]
_t.H, _t.NEW, _t.MARK, _t.EDITS = _h, ['leo_wifi_quiet.h'], (C, b'leo_wifi_quiet.h'), EDITS
build = _t.build
if __name__ == '__main__':
    _t.main()
