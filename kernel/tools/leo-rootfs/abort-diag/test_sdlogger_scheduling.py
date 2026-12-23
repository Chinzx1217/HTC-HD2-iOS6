"""Compile the real logger start and XNU run queues; catch observer-over-UI starvation.

The failure this fixture protects against is creating the SD observer at inherited
kernel priority, so a ready observation batch outranks the ready display caller.
Host substitutions cover unavailable IOKit services and thread allocation only.
"""
from pathlib import Path
import re
import subprocess
import tempfile
import unittest

ROOT = Path(__file__).resolve().parents[3]
DRIVER = ROOT / "xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform/IOS7LeoSDLogger.cpp"
KERN = ROOT / "xnu/osfmk/kern"


def function(source, signature):
    start = source.index(signature)
    opening = source.index("{", start)
    depth = 1
    end = opening + 1
    while depth:
        depth += (source[end] == "{") - (source[end] == "}")
        end += 1
    return source[start:end] + "\n"


class SDLoggerSchedulingTests(unittest.TestCase):
    def test_ready_observer_yields_to_render_and_foreground_threads(self):
        constants = {"NRQS", "IDLEPRI", "MAXPRI", "MINPRI", "BASEPRI_REALTIME",
                     "MAXPRI_KERNEL", "BASEPRI_KERNEL", "MINPRI_KERNEL",
                     "MAXPRI_RESERVED", "MINPRI_RESERVED", "MAXPRI_USER",
                     "BASEPRI_DEFAULT", "SCHED_TAILQ", "SCHED_HEADQ"}
        defines = "\n".join(
            line for name in ("sched.h", "sched_prim.h")
            for line in (KERN / name).read_text().splitlines()
            if (match := re.match(r"#define\s+(\w+)", line))
            and match[1] in constants
        )
        queues = (KERN / "queue.c").read_text()
        scheduler = (KERN / "sched_prim.c").read_text()
        threads = (KERN / "thread.c").read_text()
        production = (
            "".join(function(queues, "void\n" + name + "(")
                    for name in ("enqueue_head", "enqueue_tail"))
            + "".join(function(queues, "queue_entry_t\n" + name + "(")
                      for name in ("dequeue_head", "dequeue_tail"))
            + function(scheduler, "thread_t\nrun_queue_dequeue(")
            + function(scheduler, "boolean_t\nrun_queue_enqueue(")
            + 'extern "C" ' + function(threads, "kern_return_t\nkernel_thread_start_priority(")
            + 'extern "C" ' + function(threads, "kern_return_t\nkernel_thread_start(")
            + '#include "IOS6LeoBackgroundThread.h"\n'
            + 'static_assert(IOS6_LEO_BACKGROUND_THREAD_PRIORITY==BASEPRI_DEFAULT,"port priority must match native BASEPRI_DEFAULT");\n'
            + "#undef BASEPRI_DEFAULT\n"
            + function(DRIVER.read_text(), "bool IOS7LeoSDLogger::start(")
        )
        harness = r'''
#include <assert.h>
#include <stdint.h>
#include <string.h>
#include <stdio.h>
typedef int integer_t,boolean_t,kern_return_t,wait_result_t;
typedef void (*thread_continue_t)(void *,wait_result_t);
#define FALSE 0
#define TRUE 1
#define PROCESSOR_NULL 0
#define THREAD_NULL 0
#define KERN_SUCCESS 0
#define kIOStorageAccessReader 1
#define IOLog(...) ((void)0)
#define OSDynamicCast(type, object) dynamic_cast<type *>(object)
#define SCHED_STATS_RUNQ_CHANGE(...) ((void)0)
#define SCHED(name) host_##name
struct queue_entry {queue_entry *next,*prev;};
typedef queue_entry *queue_entry_t,*queue_t;
struct run_queue {queue_entry queues[NRQS];bool bitmap[NRQS];int highq,count,urgency;};
typedef run_queue *run_queue_t;
struct thread {queue_entry links;void *runq;int sched_pri;bool started;};
typedef thread *thread_t;
static bool host_priority_is_urgent(int){return false;}
static void setbit(int bit,bool *bits){bits[bit]=true;}
static void clrbit(int bit,bool *bits){bits[bit]=false;}
static int ffsbit(bool *bits){for(int i=0;i<NRQS;i++)if(bits[i])return i;return MAXPRI;}
static bool queue_empty(queue_t q){return q->next==q;}
static thread created;
static int createResult,creates,deallocations;
static thread_continue_t capturedContinuation;
static void *capturedParameter;
static kern_return_t kernel_thread_create(thread_continue_t continuation,void *parameter,
                                          integer_t priority,thread_t *out){
 ++creates;capturedContinuation=continuation;capturedParameter=parameter;
 if(createResult)return createResult;
 // Allocation boundary only: native thread.c inherits parent kernel_task
 // priority when the API supplies -1; explicit priority is retained.
 created={};created.sched_pri=priority<0?BASEPRI_KERNEL:priority;*out=&created;return 0;
}
static void thread_mtx_lock(thread_t){}
static void thread_mtx_unlock(thread_t){}
static void thread_start_internal(thread_t t){t->started=true;}
static void thread_deallocate(thread_t t){assert(t==&created);++deallocations;}
struct IOService {
 IOService *provider=0;int references=1;bool valid=true;
 virtual ~IOService(){}
 bool start(IOService *){return valid;}
 IOService *getProvider(){return provider;}
 bool metaCast(const char *name){return valid&&!strcmp(name,"IOS7LeoSDCC2");}
 void retain(){++references;}
 void release(){--references;}
};
struct IOMedia:IOService {bool openResult=true;int opens=0;
 bool open(IOService *,unsigned,unsigned){++opens;return openResult;}
};
struct IOBlockStorageDriver:IOService {};
static uint64_t log_now_ns(){return 123;}
struct IOS7LeoSDLogger:IOService {
 IOMedia *raw=0;IOService *device=0;bool opened=false;
 uint64_t startNs=0;int loggerState=0;enum{Pending=1,Failed=2};
 static void worker(void *,wait_result_t){}
 bool start(IOService *);
};
'''
        tail = r'''
static void init(run_queue &q){q={};for(int i=0;i<NRQS;i++)q.queues[i].next=q.queues[i].prev=&q.queues[i];}
int main(){
 IOService device;IOBlockStorageDriver storage;IOMedia media;
 storage.provider=&device;media.provider=&storage;IOS7LeoSDLogger logger;
 assert(logger.start(&media));
 assert(creates==1&&created.started&&deallocations==1);
 assert(capturedContinuation==IOS7LeoSDLogger::worker&&capturedParameter==&logger);
 assert(logger.opened&&media.opens==1&&logger.loggerState==logger.Pending);
 assert(logger.references==2&&media.references==2&&device.references==2);
 // Captured paused native guest185: backboardd render candidate fixed63;
 // SpringBoard main fixed47. The old logger inherits fixed81.
 thread render={},foreground={};render.sched_pri=63;foreground.sched_pri=47;
 run_queue q;init(q);
 run_queue_enqueue(&q,&created,SCHED_TAILQ);
 run_queue_enqueue(&q,&render,SCHED_TAILQ);
 run_queue_enqueue(&q,&foreground,SCHED_TAILQ);
 assert(run_queue_dequeue(&q,SCHED_HEADQ)==&render &&
        "ready background SD observer must not outrank display caller63");
 assert(run_queue_dequeue(&q,SCHED_HEADQ)==&foreground &&
        "ready background SD observer must not outrank foreground47");
 assert(run_queue_dequeue(&q,SCHED_HEADQ)==&created&&q.count==0);
 createResult=5;IOS7LeoSDLogger failed;int priorDeallocations=deallocations;
 assert(!failed.start(&media)&&failed.loggerState==failed.Failed);
 assert(failed.references==1&&deallocations==priorDeallocations&&creates==2);
 createResult=0;IOMedia denied;denied.provider=&storage;denied.openResult=false;
 IOS7LeoSDLogger unopened;assert(!unopened.start(&denied)&&creates==2);
 IOS7LeoSDLogger invalid;assert(!invalid.start(&device)&&creates==2);
 puts("actual logger start and XNU priority queues: render63, foreground47, observer ordering and creation failures pass");
}
'''
        with tempfile.TemporaryDirectory() as temp:
            path = Path(temp)
            (path / "kern").mkdir()
            (path / "kern/thread.h").write_text("#pragma once\n"
                "typedef int integer_t,kern_return_t,wait_result_t;\n"
                "struct thread; typedef thread *thread_t;\n"
                "typedef void (*thread_continue_t)(void *,wait_result_t);\n")
            (path / "test.cpp").write_text(defines + "\n" + harness + production + tail)
            subprocess.run(["c++", "-std=c++11", "-Wno-deprecated-register", "-fsanitize=address,undefined",
                            "-I", str(path), "-I", str(DRIVER.parent),
                            str(path / "test.cpp"), "-o", str(path / "test")], check=True)
            result = subprocess.run([str(path / "test")], text=True, capture_output=True)
            self.assertEqual(result.returncode, 0, result.stderr + result.stdout)
            print(result.stdout.strip())


if __name__ == "__main__":
    unittest.main()
