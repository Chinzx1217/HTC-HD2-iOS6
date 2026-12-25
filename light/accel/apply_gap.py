"""apply_gap.py [write [my-lock] | undo [my-lock] | out DIR]   No long pause of the tilt sensor any more. No argument = only look. For B14w.
Goes on top of light\\accel\\apply.py (in the tree since B14g); independent of light\\touchbus\\apply.py. No boot argument.

PROVEN by the code and phone-gl-9.txt: after 8 errors in a row, or 32 with too few good samples between, the driver itself rested 0.5 s,
doubled each time up to 30 s (9 times 30 s in the log). `notBefore` also held back an app opened in that time: "not detected".
B14g and later: at most 2 s while the bus is fine, still 30 s after bus faults. Single errors rested 0.25 to 4 s, a busy bus 1 s.
CHANGES
 1 rests 20, 50, 100, then 250 ms for ever; the sum of errors no longer causes one; other way of asking after every 4 failures
 2 a waiting bus: look again after 20 ms (touch clears it at its next poll); the chip keeps its setup, new setup after the 3rd, 7th ... failure in a row
 3 asked again after 5 ms also during the setup: -4 (0.3 ms each) up to 10 times as HTC does, -3 (holds the bus 20 ms) 5 times as before, twice while nothing works; one transfer a tick, touch first as before
 4 an app that sets the interval gets a try at once. The interval itself was never lost in a fault.
 5 `accel`: longest-gap (from wanting a value to getting one, without the time a finger is down), `i2c`: errors of the other chips
"""
import os
import sys

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import apply as base  # noqa: E402

T, H, ACC, CPP = base.T, base.H, base.ACC, base.A + 'IOS7LeoHIDTouch.cpp'
OLD_FAIL = ''' if(program!=leoAccelSample || consecutive>=3U)awake=false;
 program=0;
 if(!usable || consecutive>=LEO_ACCEL_CONSECUTIVE || score>=LEO_ACCEL_SCORE){
  /* Never off for good: the touch driver clears a stuck bus by itself; pause,
   * then wake the chip from the start. The pause grows while nothing works. */
  uint32_t rest=leo_accel_pause_ms(usable && pauses>2U?2U:pauses);++pauses;++paused;
  if(usable && consecutive>=LEO_ACCEL_CONSECUTIVE)leoAuxBusOwner->state.gsensor_split^=1U; /* nothing came at all: the other way */
  awake=false;consecutive=score=0;notBefore=now+(uint64_t)rest*LEO_ACCEL_MS;
  if(paused<=16U)IOLog("IOS6LEO ACCEL paused %u ms (%s), then a new start\\n",(unsigned)rest,usable?"repeated errors":"bus fault");
  return rest;
 }
 uint32_t ms=250U<<(consecutive>5U?4U:consecutive-1U);
 notBefore=now+(uint64_t)ms*LEO_ACCEL_MS;
 return ms;
}
'''
NEW_FAIL = ''' if(program!=leoAccelSample || pauses%4U==2U)awake=false; /* setup again after the 3rd, 7th ... failure without a sample */
 program=0;
 if(++pauses%4U==0U && usable)leoAuxBusOwner->state.gsensor_split^=1U; /* four in a row and no sample: the other way */
 uint32_t rest=leo_accel_rest_ms(consecutive);++paused;
 notBefore=now+(uint64_t)rest*LEO_ACCEL_MS;
 return rest;
}
'''
EDITS = [
    (H, ' uint32_t panel_resets,panel_back,', ' uint32_t aux_errors; /* failed transfers of all chips but the panel */\n uint32_t panel_resets,panel_back,'),
    (T, ' if(result==LEO_TOUCH_OK)return result;\n', ' if(result==LEO_TOUCH_OK)return result;\n ++s->aux_errors;\n'),
    (CPP, ' panel restarts=%u back=%u waiting=%u touch-faults-in-a-row=%u\\n"', ' panel restarts=%u back=%u waiting=%u touch-faults-in-a-row=%u other-chips-errors=%u\\n"'),
    (CPP, '(unsigned)s->panel_pending,(unsigned)s->touch_faults,\n', '(unsigned)s->panel_pending,(unsigned)s->touch_faults,(unsigned)s->aux_errors,\n'),
    (ACC, ' * no retry inside a tick; back-off on errors, permanent stop after repeated\n * ones or as soon as a transfer of ours leaves the bus unusable. */\n',
     ' * no retry inside a tick; after errors rests of 20 to 250 ms, never longer. */\n'),
    (ACC, 'static uint32_t leo_accel_pause_ms(unsigned before){return before>=6U?30000U:500U<<before;}\n',
     'static uint32_t leo_accel_pause_ms(unsigned before){return before>=6U?30000U:500U<<before;} /* compass only */\n'
     '/* n failures in a row. A game feels every pause; one short try each 250 ms does not delay touch. */\n'
     'static uint32_t leo_accel_rest_ms(unsigned n){return n<=1U?20U:n==2U?50U:n==3U?100U:250U;}\n'),
    (ACC, ' uint64_t probeUntil,sampledAt;int32_t shown[3];\n', ' uint64_t probeUntil,sampledAt,gapFrom;unsigned longestGap;int32_t shown[3];\n'),
    (ACC, ' probeUntil=sampledAt=0;bzero(shown', ' probeUntil=sampledAt=gapFrom=0;longestGap=0;bzero(shown'),
    (ACC, ' bool changed=intervalUS!=us;intervalUS=us;\n',
     ' bool changed=intervalUS!=us;intervalUS=us;\n if(us){notBefore=0;if(consecutive>3U)consecutive=3U;} /* an app that opens now does not wait for an old fault */\n'),
    (ACC, OLD_FAIL, NEW_FAIL),
    (ACC, 'program=0;consecutive=0;\n', 'program=0;if(finished!=leoAccelWake)consecutive=0;\n'),
    (ACC, 'if(++good>=100U){good=0;pauses=0;', 'pauses=0;if(++good>=100U){good=0;'),
    (ACC, '  if(++empties>=10U){', '  if(++empties>=3U){'),
    (ACC, ' if(now<quietUntil){if(program==leoAccelSample)program=0;return 40;}\n',
     ' if(now<quietUntil){if(program==leoAccelSample)program=0;gapFrom=now;return 40;}\n'),
    (ACC, '  program=0;awake=false;return 1000;\n }\n bool usable', '  program=0;return 20;\n }\n bool usable'),
    (ACC, ' if(r==LEO_TOUCH_NOT_READY){program=0;awake=false;return 1000;}\n', ' if(r==LEO_TOUCH_NOT_READY){program=0;return 20;}\n'),
    (ACC, ' if((r==LEO_TOUCH_BUS_ERROR || r==LEO_TOUCH_TIMEOUT) && usable && program==leoAccelSample && retries<LEO_ACCEL_RETRIES){++retries;++retried;return 5;}\n',
     ' if((r==LEO_TOUCH_BUS_ERROR || r==LEO_TOUCH_TIMEOUT) && usable){\n'
     '  /* a NACK takes 0.3 ms, a timeout holds the bus for 20 ms: 5 times as before, twice while nothing works */\n'
     '  retries+=r==LEO_TOUCH_BUS_ERROR?1U:consecutive>=3U?5U:2U;\n'
     '  if(retries<=LEO_ACCEL_RETRIES){++retried;return 5;}\n'
     ' }\n'),
    (ACC, '#define LEO_ACCEL_RETRIES 5U ', '#define LEO_ACCEL_RETRIES 10U'),
    (ACC, '  sampleDue=programStart+(uint64_t)period(now)*1000ULL;\n',
     '  sampleDue=programStart+(uint64_t)period(now)*1000ULL;\n  if(gapFrom&&now>gapFrom&&(now-gapFrom)/LEO_ACCEL_MS>longestGap)longestGap=(unsigned)((now-gapFrom)/LEO_ACCEL_MS);\n  gapFrom=now;\n'),
    (ACC, '  bool want=period(now) && !ios6leo_display_is_dark();\n',
     '  bool want=period(now) && !ios6leo_display_is_dark();\n  if(!want)gapFrom=0;else if(!gapFrom)gapFrom=now;\n'),
    (ACC, 'retried=%u pauses=%u map=', 'retried=%u rests=%u longest-gap=%u ms now=%u ms map='),
    (ACC, 'errors,retried,paused,axisMap[0]', 'errors,retried,paused,longestGap,gapFrom?(unsigned)((now-gapFrom)/LEO_ACCEL_MS):0U,axisMap[0]'),
]
base.EDITS, base.__doc__ = EDITS, __doc__

if __name__ == '__main__':
    base.main()
