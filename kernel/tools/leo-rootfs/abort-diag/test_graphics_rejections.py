from pathlib import Path
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
DRIVER = ROOT / 'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'
SOURCE = DRIVER / 'IOS7LeoDisplay.cpp'


class GraphicsRejectionTests(unittest.TestCase):
    def test_first_eight_actual_method_errors_survive_success_quota(self):
        # Production regression: using the old first16 store, admitting success,
        # changing the supplied reason, or consuming peek before SD commit fails.
        self.assertTrue((DRIVER / 'IOS7LeoGraphicsRejection.h').exists(),
                        'independent first-rejection store is missing')
        source = SOURCE.read_text()
        note = source[source.index('static void leo_graphics_note('):
                      source.index('static void leo_graphics_send_attempt(')]
        api = source[source.index('extern "C" uint32_t ios7leo_graphics_rejection_peek('):
                     source.index('#if defined(BOARD_CONFIG_QSD8250_LEO)', source.index(
                         'extern "C" uint32_t ios7leo_graphics_rejection_peek('))]
        code = r'''
#include "IOS7LeoGraphicsRejection.h"
#include <assert.h>
#include <string.h>
static LeoGraphicsState leo_graphics_state;
static LeoGraphicsEvent leo_graphics_events[LEO_GRAPHICS_EVENT_CAPACITY];
static LeoGraphicsRejectionStore leo_graphics_rejections;
static unsigned leo_graphics_losses, clock_reads, guard_busy;
static bool leo_graphics_try(){return !guard_busy;}
static void leo_graphics_unlock(){}
static void leo_graphics_drop(){++leo_graphics_losses;}
static void leo_graphics_inc(uint32_t *p){if(*p<UINT32_MAX)++*p;}
static uint64_t mach_absolute_time(){return 1000000ULL+(++clock_reads);}
static void absolutetime_to_nanoseconds(uint64_t v,uint64_t *out){*out=v;}
// XNU clock.h wraps calls for legacy AbsoluteTime. Raw uint64 callers must
// bypass that function-like macro, as the production logger already does.
#define absolutetime_to_nanoseconds(a,b) absolutetime_to_nanoseconds(__OSAbsoluteTime(a),(b))
''' + note + api + r'''
int main(){
 LeoGraphicsEvent e={};e.kind=LEO_GRAPHICS_EVENT_METHOD;e.selector=5;
 for(unsigned i=0;i<16;i++){e.transaction_lo=i+1;leo_graphics_note(e,true,true);}
 assert(leo_graphics_state.events_published==16);
 assert(leo_graphics_rejections.count==0&&clock_reads==0);
 // Ignore nonmethod errors even after the success quota filled.
 e.kind=LEO_GRAPHICS_EVENT_SEND_FAILURE;e.result=0xe00002bdU;
 leo_graphics_note(e,false,true);
 assert(leo_graphics_rejections.count==0);
 e.kind=LEO_GRAPHICS_EVENT_METHOD;e.client=0x25;e.owner_pid=13;
 e.generation_lo=0x789;e.generation_hi=3;e.transaction_hi=7;e.surface=2;
 e.mismatch=0xffffffffU;e.requested=1;e.enabled=1;e.port_present=1;
 for(unsigned i=0;i<19;i++){
  e.selector=i==1?6:5;e.result=(uint32_t)(int32_t)-536870206;
  e.reason=0x120+i;e.transaction_lo=500+i;
  leo_graphics_note(e,false,true);
 }
 assert(leo_graphics_rejections.count==8&&leo_graphics_rejections.lost==11);
 assert(leo_graphics_state.selector5_rejects==18);
 assert(leo_graphics_state.selector6_rejects==1);
 assert(leo_graphics_state.selector5_completed==16);
 assert(leo_graphics_state.events_published==16&&clock_reads==8);
 LeoGraphicsRejection a={},b={};uint32_t lost=0;
 assert(ios7leo_graphics_rejection_peek(&a,&lost)&&lost==11);
 assert(ios7leo_graphics_rejection_peek(&b,&lost)&&memcmp(&a,&b,sizeof(a))==0);
 assert(a.timestamp_ns==1000001&&a.event.sequence==1&&a.event.transaction_lo==500);
 assert(a.event.result==(uint32_t)(int32_t)-536870206&&a.event.reason==0x120);
 assert(a.event.client==0x25&&a.event.owner_pid==13&&a.event.surface==2);
 assert(a.event.transaction_hi==7&&a.event.generation_lo==0x789&&a.event.generation_hi==3);
 assert(a.event.requested&&a.event.enabled&&a.event.port_present);
 assert(!ios7leo_graphics_rejection_commit(2)); // Wrong/failed append cannot consume.
 assert(ios7leo_graphics_rejection_peek(&b,&lost)&&b.event.sequence==1);
 guard_busy=1;assert(!ios7leo_graphics_rejection_commit(1));
 assert(!ios7leo_graphics_rejection_peek(&b,&lost));guard_busy=0;
 for(unsigned i=1;i<=8;i++){
  assert(ios7leo_graphics_rejection_peek(&a,&lost)&&a.event.sequence==i);
  assert(a.event.reason==0x120+i-1&&a.event.transaction_lo==500+i-1);
  assert(ios7leo_graphics_rejection_commit(i));
  assert(!ios7leo_graphics_rejection_commit(i));
 }
 assert(!ios7leo_graphics_rejection_peek(&a,&lost)&&lost==11);
 // This is lifetime capacity, not a refillable queue.
 leo_graphics_note(e,false,true);
 assert(leo_graphics_rejections.count==8&&leo_graphics_rejections.lost==12);
 assert(!ios7leo_graphics_rejection_peek(&a,&lost));
 leo_graphics_rejections.lost=UINT32_MAX;leo_graphics_note(e,false,true);
 assert(leo_graphics_rejections.lost==UINT32_MAX);
 assert(!ios7leo_graphics_rejection_peek(0,&lost));
 assert(!ios7leo_graphics_rejection_peek(&a,0));
 // Pure helper rejects unsupported method selectors as well as success.
 LeoGraphicsRejectionStore fresh={};e.selector=3;
 assert(!leo_graphics_rejection_record(&fresh,&e,1));
 e.selector=4;e.result=0;assert(!leo_graphics_rejection_record(&fresh,&e,1));
 e.result=0xe00002bcU;assert(leo_graphics_rejection_record(&fresh,&e,7));
 assert(fresh.count==1&&fresh.events[0].event.selector==4);
 e.selector=9;assert(leo_graphics_rejection_record(&fresh,&e,8));
 assert(fresh.events[1].event.selector==9);
 assert(!leo_graphics_rejection_record(0,&e,9));
 assert(!leo_graphics_rejection_record(&fresh,0,9));
}
'''
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory)
            (path / 'rejections.cpp').write_text(code)
            subprocess.run(['c++', '-std=c++11', '-Wall', '-Wextra', '-Werror',
                            '-fsanitize=address,undefined', '-I', str(DRIVER),
                            str(path / 'rejections.cpp'), '-o', str(path / 'rejections')],
                           check=True)
            subprocess.run([str(path / 'rejections')], check=True)

    def test_callsite_preserves_exact_completed_method_result(self):
        source = SOURCE.read_text()
        wrapper = source[source.index('IOReturn IOS7LabFramebufferClient::externalMethod('):
                         source.index('IOReturn IOS7LabFramebufferClient::performExternalMethod(')]
        self.assertIn('IOReturn result=performExternalMethod(selector,args,&note);', wrapper)
        self.assertIn('noteGraphics(LEO_GRAPHICS_EVENT_METHOD,selector,result,note)', wrapper)
        self.assertIn('return result;', wrapper)
        self.assertIn('event.result=(uint32_t)result;event.reason=note.reason;', source)
        note = source[source.index('static void leo_graphics_note('):
                      source.index('static void leo_graphics_send_attempt(')]
        self.assertIn('leo_graphics_rejection_record(', note,
                      'actual method result is not captured independently')
        self.assertLess(note.index('leo_graphics_rejection_record('),
                        note.index('if(published)'))


if __name__ == '__main__':
    unittest.main()
