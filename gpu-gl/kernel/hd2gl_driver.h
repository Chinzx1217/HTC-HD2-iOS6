/*
 * The GL driver's door (IOService "IOS6LeoGLDriver") and what it needs from the two files next to it.
 * The first part is also used by the engine in user space.
 */
#ifndef HD2GL_DRIVER_H
#define HD2GL_DRIVER_H
#include <stdint.h>

#define HD2GL_SERVICE "IOS6LeoGLDriver"
enum {
	HD2GL_CALL_INFO = 0,            /* out: interface version, 1 = the GPU is still in use, 0 = given up until the next start; if there is room: surfaces per list */
	HD2GL_CALL_NEW = 1,             /* in: bytes; out: id, address in the caller */
	HD2GL_CALL_FREE = 2,            /* in: id */
	HD2GL_CALL_DRAW = 3             /* in: a list as structure; out: reason, detail. Returns when the picture is in memory */,
	HD2GL_CALL_REPORT = 4,          /* in: kind, a, b, from the engine to IOS6LeoGLSwitch.cpp */
	HD2GL_CALL_LOG = 5              /* in: a line of text as structure, for the console; launchd's stderr goes nowhere */
};
#define HD2GL_INTERFACE 3u
/* reason: 0 = drawn; 1..99 = rule of hd2gl_check, 100.. = hd2gl_pm4: in both cases nothing was drawn; from 200 on: */
enum { HD2GL_NO_GPU = 200, HD2GL_NO_ROOM, HD2GL_BAD_PAGE, HD2GL_FAULT, HD2GL_STUCK };
#define HD2GL_NOTHING_DRAWN(reason) ((reason) && (reason) < HD2GL_FAULT)
#define HD2GL_MAX_BUFFERS 256u
#define HD2GL_MAX_BUFFER_BYTES (24u * 1024u * 1024u)     /* all buffers of all callers */

#ifdef KERNEL
class IOMemoryDescriptor;
extern "C" {
/* IOS6LeoGPU.cpp. One caller at a time: the driver holds its own lock, the serial command must keep out while acquired */
int ios6leo_gpu_acquire(void);                          /* power, reset, ring. <0 = no GPU; 1 = just started, all state lost; 0 = was running */
void ios6leo_gpu_release(void);                         /* idle, then power off */
int ios6leo_gpu_mmu(uint32_t config, uint32_t range, uint32_t table, uint32_t errorPage);     /* physical addresses; while idle; read back */
void ios6leo_gpu_mmu_invalidate(void);                  /* the table was changed */
uint32_t ios6leo_gpu_fault(uint32_t *address);          /* MH_INTERRUPT_STATUS and MH_MMU_PAGE_FAULT, then cleared */
/* an indirect buffer, then a fence (cache flush, value to a physical address), then wait until it is there and the GPU is idle; 0 = done */
int ios6leo_gpu_submit(uint32_t cmdAddress, uint32_t words, uint32_t fenceAddress, uint32_t fenceValue, uint32_t msLimit);

/* IOS6LeoGLSwitch.cpp */
void ios6leo_gl_failed(const char *why, uint32_t detail);       /* given up until the next start; called without a lock held */
int ios6leo_gl_report(int pid, uint32_t kind, uint32_t a, uint32_t b);
/* IOS6LeoGLDriver.cpp, for the switch: 1 = offered and not given up */
int ios6leo_gl_ready(void);

/* IOS7LeoDisplay.cpp. A surface the task has open itself; it stays, wired, until it is dropped. 0 = not the caller's */
uint32_t ios7lab_surface_hold(task_t task, uint32_t id, IOMemoryDescriptor **pixels);           /* its bytes */
void ios7lab_surface_drop(uint32_t id);
int ios7lab_surface_read_only(uint32_t id);                    /* its owner may only read it: so may the GPU */
uint32_t ios7lab_surface_read_only_count(void);
}
#endif
#endif
