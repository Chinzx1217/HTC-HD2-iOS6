"""apply_tilt.py [write [my-lock] | undo [my-lock] | out DIR]   Tilt while a finger is down, and spacing of the light sensor. No argument = only look.
Goes on top of apply_gap.py. Two boot arguments, both default 0 (= as before):
 leo_gtouch=1       the accelerometer is also read while a finger is on the glass: ONE short transfer (about 0.6 ms) between two touch
                    reports, only while the panel's line says "nothing waits", in the first 5 ms after a report was read (or when no report
                    came for 30 ms). A failed transfer is repeated 3 times at most with a finger down, each time after
                    the next report, never after a 20 ms timeout; then 100 ms rest, 250 ms from the 3rd failure on. No 150 ms wait after the release.
 leo_micro_space=1  one microP job at a time: no light, proximity or notification-light transfer between the accelerometer's request and its
                    last axis (80 ms at most), and the accelerometer waits 20 ms after each of those and after a brightness command.
`accel` prints touch-reads= (accelerometer transfers with a finger down).
"""
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import apply_gap  # noqa: E402

base = apply_gap.base
T, H, ACC = apply_gap.T, apply_gap.H, apply_gap.ACC
EDITS = [
    (H, ' uint32_t aux_errors; /* failed transfers of all chips but the panel */\n',
     ' uint32_t aux_errors; /* failed transfers of all chips but the panel */\n'
     ' uint32_t gsensor_touch,gsensor_turn,gsensor_shared; /* leo_gtouch; one transfer allowed since the last report; how many */\n'
     ' uint32_t micro_space;uint64_t touch_read_ns,micro_hold_ns,micro_rest_ns; /* leo_micro_space */\n'),
    (T, ' s->touch_faults=0;bus_progress(s);\n contacts=', ' s->touch_faults=0;bus_progress(s);s->touch_read_ns=s->transfer_start_ns;s->gsensor_turn=1;\n contacts='),
    (T, 'static int gsensor_register(uint32_t reg)\n', '''/* With leo_gtouch the accelerometer may also use the gap between two touch reports. */
static int accel_gate(LeoTouchState *s)
{
 uint64_t now,since;
 now=s->io.now_ns(s->io.cookie);
 if(now<s->micro_rest_ns)return LEO_TOUCH_NOT_READY;
 if(!s->gsensor_touch || !s->last_contacts)return gsensor_gate(s);
 if(!s->ready || s->panel_pending || s->touch_faults)return LEO_TOUCH_NOT_READY;
 if(now<s->transfer_start_ns || now-s->transfer_start_ns<GSENSOR_SPACING_NS)return LEO_TOUCH_NOT_READY;
 since=now-s->touch_read_ns;
 if(since<30000000ULL && (!s->gsensor_turn || since>=5000000ULL))return LEO_TOUCH_NOT_READY;
 if(gpio_high(s,92U)<=0)return LEO_TOUCH_NOT_READY;
 s->gsensor_turn=0;++s->gsensor_shared;
 return LEO_TOUCH_OK;
}
static void micro_rest(LeoTouchState *s)
{if(s->micro_space)s->micro_rest_ns=s->io.now_ns(s->io.cookie)+20000000ULL;}
static int gsensor_register(uint32_t reg)
'''),
    (T, '''gsensor_register(data[0]))))return LEO_TOUCH_ARGUMENT;
 r=gsensor_gate(s);if(r!=LEO_TOUCH_OK)return r;
 r=auxiliary_complete(s,0x66U,auxiliary_write_once(s,0x66U,cmd,data,n));
 if(r==LEO_TOUCH_OK)bus_progress(s);
''', '''gsensor_register(data[0]))))return LEO_TOUCH_ARGUMENT;
 r=accel_gate(s);if(r!=LEO_TOUCH_OK)return r;
 r=auxiliary_complete(s,0x66U,auxiliary_write_once(s,0x66U,cmd,data,n));
 if(r==LEO_TOUCH_OK)bus_progress(s);
 if(r==LEO_TOUCH_OK && cmd==0x76U && s->micro_space)s->micro_hold_ns=s->io.now_ns(s->io.cookie)+80000000ULL;
'''),
    (T, '''(cmd>=0x77U&&cmd<=0x79U)))return LEO_TOUCH_ARGUMENT;
 r=gsensor_gate(s);if(r!=LEO_TOUCH_OK)return r;
''', '''(cmd>=0x77U&&cmd<=0x79U)))return LEO_TOUCH_ARGUMENT;
 r=accel_gate(s);if(r!=LEO_TOUCH_OK)return r;
'''),
    (T, ':sensor_read_once(s,cmd,data,n,0U);\n', ':sensor_read_once(s,cmd,data,n,0U);\n if(r==LEO_TOUCH_OK && cmd==0x79U)s->micro_hold_ns=0;\n'),
    (T, ' if(!s||mode>4U)return LEO_TOUCH_ARGUMENT;\n r=gsensor_gate(s);if(r!=LEO_TOUCH_OK)return r;\n',
     ' if(!s||mode>4U)return LEO_TOUCH_ARGUMENT;\n if(s->io.now_ns(s->io.cookie)<s->micro_hold_ns)return LEO_TOUCH_NOT_READY;\n r=gsensor_gate(s);if(r!=LEO_TOUCH_OK)return r;\n'),
    (T, 'auxiliary_write_once(s,0x66U,0x51U,data,2U));\n', 'auxiliary_write_once(s,0x66U,0x51U,data,2U));micro_rest(s);\n'),
    (T, ' uint64_t now;\n if(!proximity)return gsensor_gate(s);\n if(!s->ready)return LEO_TOUCH_NOT_READY;\n now=s->io.now_ns(s->io.cookie);\n',
     ' uint64_t now=s->io.now_ns(s->io.cookie);\n if(now<s->micro_hold_ns)return LEO_TOUCH_NOT_READY;\n if(!proximity)return gsensor_gate(s);\n if(!s->ready)return LEO_TOUCH_NOT_READY;\n'),
    (T, 'on?0x90U:0x91U,data,2U));\n', 'on?0x90U:0x91U,data,2U));micro_rest(s);\n'),
    (T, ' r=sensor_read_once(s,cmd,data,n,way);\n', ' r=sensor_read_once(s,cmd,data,n,way);micro_rest(s);\n'),
    (T, '''  r=auxiliary_complete(s,target,auxiliary_write_once(s,target,cmd,data,n));
  if(r==LEO_TOUCH_OK){bus_progress(s);return r;}
''', '''  r=auxiliary_complete(s,target,auxiliary_write_once(s,target,cmd,data,n));
  if(s->micro_space)s->micro_rest_ns=s->io.now_ns(s->io.cookie)+20000000ULL; /* the brightness never waits */
  if(r==LEO_TOUCH_OK){bus_progress(s);return r;}
'''),
    (ACC, ' lock=IOLockAlloc();queue=new IOS7LeoHIDQueue;\n', ''' value=0;(void)PE_parse_boot_argn("leo_gtouch",&value,sizeof(value));leoAuxBusOwner->state.gsensor_touch=value==1U?1U:0U;
 value=0;(void)PE_parse_boot_argn("leo_micro_space",&value,sizeof(value));leoAuxBusOwner->state.micro_space=value==1U?1U:0U;
 lock=IOLockAlloc();queue=new IOS7LeoHIDQueue;
'''),
    (ACC, ' if(touch->previousDown)r=LEO_TOUCH_NOT_READY;\n', ' if(touch->previousDown && !touch->state.gsensor_touch)r=LEO_TOUCH_NOT_READY;\n'),
    (ACC, ' if(down || releases!=seenReleases){', ' bool shared=touch->state.gsensor_touch!=0;\n if(!shared && (down || releases!=seenReleases)){'),
    (ACC, 'now-programStart>60ULL*LEO_ACCEL_MS)program=0;\n  return busyRun>50U?40:4;\n',
     'now-programStart>(shared && down?150ULL:60ULL)*LEO_ACCEL_MS)program=0;\n  return busyRun>50U?40:shared && down?2:4;\n'),
    (ACC, ' if((r==LEO_TOUCH_BUS_ERROR || r==LEO_TOUCH_TIMEOUT) && usable){\n',
     ' if(r!=LEO_TOUCH_OK && shared && down){\n  if(r==LEO_TOUCH_BUS_ERROR && usable && retries<3U){++retries;++retried;return 8;}\n  (void)fail(r,op,usable,now);if(consecutive<3U){notBefore=now+100ULL*LEO_ACCEL_MS;return 100;}return 250;} /* never in the finger\'s way */\n'
     ' if((r==LEO_TOUCH_BUS_ERROR || r==LEO_TOUCH_TIMEOUT) && usable){\n'),
    (ACC, 'longest-gap=%u ms now=%u ms map=%u%u%u', 'longest-gap=%u ms now=%u ms touch-reads=%u map=%u%u%u'),
    (ACC, 'gapFrom?(unsigned)((now-gapFrom)/LEO_ACCEL_MS):0U,axisMap[0]', 'gapFrom?(unsigned)((now-gapFrom)/LEO_ACCEL_MS):0U,(unsigned)leoAuxBusOwner->state.gsensor_shared,axisMap[0]'),
]


def merged():
    """for the check while apply_gap is not in the tree yet: both, only in memory"""
    text = open(ACC, 'rb').read()
    return (EDITS if b'leo_accel_rest_ms' in text else apply_gap.EDITS + EDITS)


base.EDITS, base.__doc__ = EDITS, __doc__

if __name__ == '__main__':
    base.main()
