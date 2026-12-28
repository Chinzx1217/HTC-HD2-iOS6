"""apply.py check|write [my-lock]|undo [my-lock]   leo_gps_dark=1 (leo_gps_dark.h): the GPS receiver in the dark. For the build after B28."""
import os
import sys
sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.dirname(os.path.dirname(H)) + r'\wheel')
import apply as a  # noqa: E402
a.H, a.NEW = H, ['leo_gps_dark.h']
P = a.A + 'IOS6LeoGPS.h'
a.MARK = (P, b'leo_gps_dark.h')
a.EDITS = [
    (P, 'static int gpsMode;                                             /* leo_gps */\n',
     '#include "leo_gps_dark.h"\nextern "C" int ios6leo_display_is_dark(void);\nstatic int gpsDark;static struct leo_gps_dark gpsNight;         /* leo_gps_dark=1; gpsNight: worker only */\n'
     'static int gpsMode;                                             /* leo_gps */\n'),
    (P, ' if(gpsMode==5){gpsMode=1;gpsClock=2;}', ' (void)PE_parse_boot_argn("leo_gps_dark",&gpsDark,sizeof(gpsDark));\n if(gpsMode==5){gpsMode=1;gpsClock=2;}'),
    (P, '  if(good)lost=t;\n', '  if(good)lost=t;\n  if(gpsDark==1&&!gps_manual()&&leo_gps_dark_step(&gpsNight,t,ios6leo_display_is_dark()!=0,good)){\n'
        '   IOLog("leo-gps: dark and no position, off for %u minutes or until the screen lights\\n",(unsigned)LEO_GPS_DARK_REST/60U);e=GPS_NO_FIX;break;\n  }\n'),
    (P, ' if(!gps_manual()&&!gps_wait_wanted(GPS_SETTLE_MS))return;       /* opened and closed again at once */\n',
     ' if(gpsDark==1&&!gps_manual()&&leo_gps_dark_rests(&gpsNight,now_ns(),ios6leo_display_is_dark()!=0)){\n'
     '  AbsoluteTime until;clock_interval_to_deadline(2000,kMillisecondScale,&until);\n'
     '  IOLockLock(gpsLock);gpsNow.state=GPS_RESTING;if(!gps_manual())(void)IOLockSleepDeadline(gpsLock,&gpsNode,until,THREAD_UNINT);IOLockUnlock(gpsLock);\n'
     '  return;\n }\n'
     ' if(!gps_manual()&&!gps_wait_wanted(GPS_SETTLE_MS))return;       /* opened and closed again at once */\n'),
    (P, ' if(e)(void)gps_wait_wanted((e==GPS_NO_FIX?',
     ' if(gpsDark==1&&e&&!manual){\n  const int dark=ios6leo_display_is_dark()!=0;\n  if(e!=GPS_NO_FIX)leo_gps_dark_failed(&gpsNight,now_ns(),dark);\n'
     '  if(leo_gps_dark_rests(&gpsNight,now_ns(),dark))return;          /* the next pass waits, and looks for light */\n }\n'
     ' if(e)(void)gps_wait_wanted((e==GPS_NO_FIX?'),
]
if __name__ == '__main__':
    a.main()