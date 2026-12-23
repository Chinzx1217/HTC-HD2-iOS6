"""Real async serializer, Mach send/queue and pacing callback under backpressure.

No RF or phone timing claim. Returning the pacing call to SEND_ALWAYS must
reproduce an ever-growing stale-tick queue; treating timeout as terminal must
stop rearming. Generic IOKit async completion must retain its original semantics.
"""
from pathlib import Path
import subprocess,tempfile,unittest
from test_vsync_deadline import method,ROOT,DRIVER

class VsyncBackpressureTests(unittest.TestCase):
 def test_slow_receiver_bounds_ticks_and_recovers_without_losing_generic_completions(self):
  display=(DRIVER/'IOS7LeoDisplay.cpp').read_text()
  io=(ROOT/'xnu/iokit/Kernel/IOUserClient.cpp').read_text()
  ipc=(ROOT/'xnu/osfmk/kern/ipc_mig.c').read_text()
  queue=(ROOT/'xnu/osfmk/ipc/ipc_mqueue.c').read_text()
  header=(Path(__file__).with_name('vsync_fixture.h')).read_text()
  header=header.replace('vsyncPort=1;', 'vsyncPort=4;')
  header=header.replace('typedef uint64_t AbsoluteTime,io_user_reference_t,mach_port_t;', 'typedef uint64_t AbsoluteTime,io_user_reference_t;typedef uint32_t mach_port_t;')
  header=header.replace('static uint64_t tick,sendEnd;', 'static int native_async_send(OSAsyncReference64,IOReturn,io_user_reference_t*,unsigned,bool);\nstatic uint64_t tick,sendEnd;')
  old='memcpy(payload,v,sizeof(payload));++sends;tick=sendEnd;if(changeGenerationOnSend)++vsyncGeneration;return sendResult;'
  new='memcpy(payload,v,sizeof(payload));++sends;tick=sendEnd;if(changeGenerationOnSend)++vsyncGeneration;return native_async_send(ref,result,v,n,false);'
  header=header.replace('IOReturn sendAsyncResult64(OSAsyncReference64,IOReturn,io_user_reference_t*v,unsigned n)', 'IOReturn sendAsyncResult64(OSAsyncReference64 ref,IOReturn result,io_user_reference_t*v,unsigned n)').replace(old,new)
  header=header.replace(' IOReturn sendAsyncResult64NonBlocking(OSAsyncReference64 r,IOReturn x,io_user_reference_t*v,unsigned n){return sendAsyncResult64(r,x,v,n);}', '''
 IOReturn sendAsyncResult64NonBlocking(OSAsyncReference64 ref,IOReturn result,io_user_reference_t*v,unsigned n){assert(!lockDepth&&portRefs==1);++sends;tick=sendEnd;return native_async_send(ref,result,v,n,true);}
''')
  header=header.replace('static void setAsyncReference64(OSAsyncReference64,mach_port_t,io_user_reference_t,io_user_reference_t){}', 'static void setAsyncReference64(OSAsyncReference64 ref,mach_port_t p,io_user_reference_t cb,io_user_reference_t rc){ref[0]=p;ref[1]=cb;ref[2]=rc;}')
  api=r'''
#include <stdlib.h>
#include <stddef.h>
#include <vector>
typedef uint32_t mach_msg_size_t,mach_msg_option_t,mach_msg_timeout_t,natural_t;
typedef int mach_msg_return_t,spl_t,kern_return_t;typedef unsigned UInt32;
struct mach_msg_header_t{uint32_t msgh_bits,msgh_size;mach_port_t msgh_remote_port,msgh_local_port;uint32_t msgh_reserved;int32_t msgh_id;};
struct OSNotificationHeader{mach_msg_size_t size;natural_t type;uint32_t reference[8];};
struct OSNotificationHeader64{mach_msg_size_t size;natural_t type;OSAsyncReference64 reference;};
struct IOAsyncCompletionContent{IOReturn result;};
struct Kmsg{mach_msg_header_t *ikm_header;};typedef Kmsg*ipc_kmsg_t;
struct Mqueue{unsigned imq_msgcount=0,imq_qlimit=5;bool imq_fullwaiters=false;unsigned imq_wait_queue=0;};typedef Mqueue*ipc_mqueue_t;
static Mqueue mq;static unsigned allocs,frees,blocks,qlock;static int getError,copyError,forcedSend;
static std::vector<std::vector<unsigned char> > packets;
enum{MACH_MSG_SUCCESS=0,MACH_SEND_INTERRUPTED=0x10000007,MACH_SEND_INVALID_DEST=0x10000003,MACH_SEND_NO_BUFFER=0x1000000d,
 MACH_SEND_ALWAYS=1,MACH_SEND_TIMEOUT=2,MACH_MSG_TIMEOUT_NONE=0,MACH_MSG_TYPE_PORT_SEND_ONCE=18,MACH_MSG_TYPE_COPY_SEND=19,
 THREAD_WAITING=1,THREAD_TIMED_OUT=2,THREAD_AWAKENED=3,THREAD_INTERRUPTED=4,THREAD_RESTART=5,THREAD_ABORTSAFE=1,
 TRUE=1,KERN_SUCCESS=0,MACH_PORT_NULL=0,kOSAsyncRefCount=8,IPC_MQUEUE_FULL=1,kMaxAsyncArgs=16,kOSNotificationMessageID=53,kIOAsyncCompletionNotificationType=150,kIOUCAsync0Flags=3,kIOUCAsync64Flag=1,
 kIOReturnSuccess=0,kIOReturnMessageTooLarge=-100};
#define MACH_MSGH_BITS_REMOTE(b) ((b)&255)
#define MACH_MSGH_BITS(r,l) ((r)|((l)<<8))
#define REF32(x) ((int)(x))
#define imq_full(m) ((m)->imq_msgcount >= (m)->imq_qlimit)
#define imq_full_kernel(m) ((m)->imq_msgcount >= 1024U)
#define ipc_kmsg_send_always(k) ipc_kmsg_send(k,MACH_SEND_ALWAYS,MACH_MSG_TIMEOUT_NONE)
#define counter(x) ((void)0)
#define THREAD_CONTINUE_NULL 0
static void imq_unlock(ipc_mqueue_t){assert(qlock==1);--qlock;}static void splx(spl_t){}
struct Thread{};typedef Thread*thread_t;static Thread thread;
static thread_t current_thread(){return &thread;}static void thread_lock(thread_t){}static void thread_unlock(thread_t){}
static void clock_interval_to_deadline(unsigned,unsigned,uint64_t*){assert(false);}
static int wait_queue_assert_wait64_locked(unsigned*,int,int,uint64_t,thread_t){++blocks;return THREAD_WAITING;}
static int thread_block(int){assert(false);return 0;}static void panic(const char*){assert(false);}
static void ipc_kmsg_free(ipc_kmsg_t k){free(k->ikm_header);delete k;++frees;}
static void ipc_kmsg_destroy(ipc_kmsg_t k){ipc_kmsg_free(k);}
static void ipc_mqueue_post(ipc_mqueue_t,ipc_kmsg_t k){auto *b=(unsigned char*)k->ikm_header;packets.emplace_back(b,b+k->ikm_header->msgh_size);ipc_kmsg_free(k);}
'''
  api+=method(queue,'mach_msg_return_t\nipc_mqueue_send(')
  api+=r'''
static int ipc_kmsg_get_from_kernel(mach_msg_header_t*m,mach_msg_size_t n,ipc_kmsg_t*k){if(getError)return getError;*k=new Kmsg;(*k)->ikm_header=(mach_msg_header_t*)malloc(n);memcpy((*k)->ikm_header,m,n);++allocs;return 0;}
static int ipc_kmsg_copyin_from_kernel(ipc_kmsg_t){return copyError;}
static int ipc_kmsg_send(ipc_kmsg_t k,mach_msg_option_t options,mach_msg_timeout_t timeout){if(forcedSend)return forcedSend;assert(!qlock);++qlock;return ipc_mqueue_send(&mq,k,options,timeout,0);}
'''
  api+=method(ipc,'mach_msg_return_t\nmach_msg_send_from_kernel_proper(')
  if 'mach_msg_send_from_kernel_proper_nonblocking(' in ipc:
   api+=method(ipc,'mach_msg_return_t\nmach_msg_send_from_kernel_proper_nonblocking(')
  api+='\nstruct IOUserClient {static IOReturn sendAsyncResult64(OSAsyncReference64,IOReturn,io_user_reference_t*,unsigned); static IOReturn sendAsyncResult64NonBlocking(OSAsyncReference64,IOReturn,io_user_reference_t*,unsigned);};\n'
  if 'io_user_client_send_async_result64(' in io:
   api+=method(io,'static IOReturn io_user_client_send_async_result64(')
  api+=method(io,'IOReturn IOUserClient::sendAsyncResult64(')
  if 'IOReturn IOUserClient::sendAsyncResult64NonBlocking(' in io:
   api+=method(io,'IOReturn IOUserClient::sendAsyncResult64NonBlocking(')
  else:
   api+='\nIOReturn IOUserClient::sendAsyncResult64NonBlocking(OSAsyncReference64 r,IOReturn x,io_user_reference_t*a,unsigned n){return sendAsyncResult64(r,x,a,n);}\n'
  api+=r'''
static int native_async_send(OSAsyncReference64 r,IOReturn x,io_user_reference_t*a,unsigned n,bool bounded){return bounded?IOUserClient::sendAsyncResult64NonBlocking(r,x,a,n):IOUserClient::sendAsyncResult64(r,x,a,n);}
'''
  # Reuse the driver test primitives but compile the actual IPC queue first.
  api=api.replace('kIOReturnSuccess=0,kIOReturnMessageTooLarge=-100','kIOReturnMessageTooLarge=-100')
  marker='static uint64_t tick,sendEnd;'
  header=header.replace(marker,api+'\n'+marker)
  code=header+'\n'.join(method(display,x) for x in ('IOReturn IOS7LabFramebufferClient::applyVsyncTimer(','void IOS7LabFramebufferClient::emitVsyncGated(','void IOS7LabFramebufferClient::stopVsyncGated('))
  code+=r'''
int main(){
 IOS7LabFramebufferClient c;
 // Two seconds with a stopped receiver: pacing must respect its actual limit.
 for(unsigned i=0;i<120;i++){tick=sendEnd=16667ULL*(i+1);c.emitVsyncGated(&c.timer);assert(c.vsyncEnabled&&c.timer.target>tick);}
 assert(mq.imq_msgcount<=5);assert(blocks==0&&portRefs==0&&allocs==frees);
 // After a receiver drains, a fresh timestamp is sent and normal pacing resumes.
 mq.imq_msgcount=0;tick=sendEnd=3000000;c.emitVsyncGated(&c.timer);assert(mq.imq_msgcount==1&&c.vsyncEnabled);
 // Generic async completion still retains SEND_ALWAYS semantics; byte wire is identical.
 OSAsyncReference64 r={4,22,33,0,0,0,0,0};io_user_reference_t a[6]={1,2,3,4,5,6};mq.imq_msgcount=0;
 assert(IOUserClient::sendAsyncResult64(r,7,a,6)==0);auto ordinary=packets.back();mq.imq_msgcount=0;
 assert(IOUserClient::sendAsyncResult64NonBlocking(r,7,a,6)==0);auto bounded=packets.back();
 // msgh_reserved is ignored/rewritten by native IPC, not initialized by the original serializer.
 memset(ordinary.data()+offsetof(mach_msg_header_t,msgh_reserved),0,4);memset(bounded.data()+offsetof(mach_msg_header_t,msgh_reserved),0,4);assert(ordinary==bounded);
 r[0]=5;mq.imq_msgcount=0;assert(IOUserClient::sendAsyncResult64(r,7,a,6)==0);ordinary=packets.back();mq.imq_msgcount=0;
 assert(IOUserClient::sendAsyncResult64NonBlocking(r,7,a,6)==0);bounded=packets.back();memset(ordinary.data()+offsetof(mach_msg_header_t,msgh_reserved),0,4);memset(bounded.data()+offsetof(mach_msg_header_t,msgh_reserved),0,4);assert(ordinary==bounded);
 mq.imq_msgcount=5;assert(IOUserClient::sendAsyncResult64(r,7,a,6)==0&&mq.imq_msgcount==6);
 for(int error:{MACH_SEND_INVALID_DEST,MACH_SEND_NO_BUFFER}){forcedSend=error;IOS7LabFramebufferClient fail;tick=sendEnd=4000000;fail.emitVsyncGated(&fail.timer);assert(!fail.vsyncEnabled&&!fail.timer.target&&portRefs==0);}
 forcedSend=0;copyError=-22;unsigned before=allocs;assert(IOUserClient::sendAsyncResult64NonBlocking(r,0,a,6)==-22&&allocs==before+1&&allocs==frees);copyError=0;
 getError=-23;before=allocs;assert(IOUserClient::sendAsyncResult64NonBlocking(r,0,a,6)==-23&&allocs==before);getError=0;
 c.stopVsyncGated();before=sends;c.emitVsyncGated(&c.timer);assert(sends==before&&blocks==0&&allocs==frees);
}
'''
  with tempfile.TemporaryDirectory() as td:
   p=Path(td);(p/'case.cpp').write_text(code)
   subprocess.run(['c++','-std=c++11','-DBOARD_CONFIG_QSD8250_LEO=1','-Wall','-Wextra','-Wno-unused-function','-Wno-unused-variable','-fsanitize=address,undefined','-I'+str(DRIVER),str(p/'case.cpp'),'-o',str(p/'case')],check=True)
   r=subprocess.run([str(p/'case')],capture_output=True,text=True)
   self.assertEqual(r.returncode,0,r.stdout+r.stderr)
if __name__=='__main__':unittest.main()
