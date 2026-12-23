/*
 * iOS 6 bring-up diagnostic (QSD8250_LEO only).
 *
 * At the SD logger's observation milestones, record every thread of
 * SpringBoard and backboardd (one SD log record per line, written by the
 * logger worker, not the console spool): scheduler state, wait event, saved
 * user pc/lr/sp/r7/r0/r1/r12 and up to ten return addresses from the r7
 * frame-pointer chain.
 * User memory is read through the task's own pmap and the kernel linear map,
 * resident pages only: no fault, no map switch, nothing is written. Unreadable
 * frames simply end the chain. The main executable base comes from
 * dyld_all_image_infos (infoArray[0].imageLoadAddress) so non-cache addresses
 * can be symbolized offline.
 */
#if defined(BOARD_CONFIG_QSD8250_LEO)

#include <mach/mach_types.h>
#include <kern/kern_types.h>
#include <kern/task.h>
#include <kern/thread.h>
#include <kern/processor.h>
#include <kern/locks.h>
#include <kern/misc_protos.h>
#include <vm/vm_map.h>
#include <vm/pmap.h>
#include <arm/pmap.h>
#include <string.h>

extern char *proc_name_address(void *p);
extern int proc_pid(void *p);
extern unsigned long gPhysBase;
extern uint32_t avail_end;

#define LEO_SS_TASKS    6U
#define LEO_SS_THREADS  24U
#define LEO_SS_FRAMES   10U
#define LEO_SS_USER_TOP 0x80000000U

static int leo_ss_read32(pmap_t pmap, uint32_t va, uint32_t *out)
{
    ppnum_t pn;
    uint64_t pa;

    if (!pmap || (va & 3U) || va < 0x1000U || va > LEO_SS_USER_TOP - 4U)
        return 0;
    pn = pmap_find_phys(pmap, (addr64_t)va);
    if (!pn)
        return 0;
    pa = ((uint64_t)pn << PAGE_SHIFT) | (va & PAGE_MASK);
    if (pa < gPhysBase || pa + 4U > avail_end)
        return 0;
    *out = *(volatile uint32_t *)phys_to_virt((uint32_t)pa);
    return 1;
}

int ios6leo_stackshot_pid;   /* USB monitor "stack PID": only this process */
static int leo_ss_interesting(task_t task)
{
    const char *name;

    if (!task || !task->bsd_info)
        return 0;
    if (ios6leo_stackshot_pid)
        return proc_pid(task->bsd_info) == ios6leo_stackshot_pid;
    name = proc_name_address(task->bsd_info);
    return name && (!strncmp(name, "SpringBoard", 11) || !strncmp(name, "backboardd", 10) ||
                    !strncmp(name, "DataMigrator", 12) || !strcmp(name, "lsd") ||
                    !strcmp(name, "installd") || !strcmp(name, "launchd"));
}

typedef int (*ios6leo_stackshot_emit_t)(void *ctx, const char *line, unsigned int len);

static int leo_ss_emit(ios6leo_stackshot_emit_t emit, void *ctx, char *line, int n, unsigned int cap)
{
    if (n <= 0)
        return 1;
    if ((unsigned int)n >= cap)
        n = (int)cap - 1;
    return emit(ctx, line, (unsigned int)n);
}

/* Words of a user process, for the USB monitor ("peek"). Reads present pages
 * only; returns how many words were read. */
unsigned int ios6leo_user_words(int pid, uint32_t va, uint32_t *out, unsigned int count)
{
    task_t task, found = TASK_NULL;
    unsigned int n = 0;

    lck_mtx_lock(&tasks_threads_lock);
    queue_iterate(&tasks, task, task_t, tasks) {
        if (task->bsd_info && proc_pid(task->bsd_info) == pid) {
            task_reference(task);
            found = task;
            break;
        }
    }
    lck_mtx_unlock(&tasks_threads_lock);
    if (found == TASK_NULL)
        return 0;
    if (found->map)
        while (n < count && leo_ss_read32(vm_map_pmap(found->map), va + 4U * n, &out[n]))
            n++;
    task_deallocate(found);
    return n;
}

/* Each line becomes one SD log record (emit returns 0 to stop). */
void ios6leo_stackshot(unsigned int milestone, ios6leo_stackshot_emit_t emit, void *ctx)
{
    task_t found[LEO_SS_TASKS];
    unsigned int ntask = 0, i;
    task_t task;
    char line[432];
    int ok = 1;

    lck_mtx_lock(&tasks_threads_lock);
    queue_iterate(&tasks, task, task_t, tasks) {
        if (ntask < LEO_SS_TASKS && leo_ss_interesting(task)) {
            task_reference(task);
            found[ntask++] = task;
        }
    }
    lck_mtx_unlock(&tasks_threads_lock);

    for (i = 0; i < ntask; i++) {
        thread_t held[LEO_SS_THREADS];
        unsigned int nthread = 0, j;
        thread_t thread;
        pmap_t pmap;
        uint32_t info, array = 0, base = 0, slide = 0;

        task = found[i];
        task_lock(task);
        queue_iterate(&task->threads, thread, thread_t, task_threads) {
            if (nthread < LEO_SS_THREADS) {
                thread_reference(thread);
                held[nthread++] = thread;
            }
        }
        task_unlock(task);

        pmap = task->map ? vm_map_pmap(task->map) : NULL;
        info = (uint32_t)task->all_image_info_addr;
        if (info && leo_ss_read32(pmap, info + 8U, &array) && array)
            (void)leo_ss_read32(pmap, array, &base);
        /* iOS 6 dyld_all_image_infos (size 0x54): sharedCacheSlide at +80 */
        if (info)
            (void)leo_ss_read32(pmap, info + 80U, &slide);
        if (ok)
            ok = leo_ss_emit(emit, ctx, line, snprintf(line, sizeof(line),
                "STACKSHOT M=%u pid=%d %s threads=%u image-infos=%08x main-base=%08x cache-slide=%08x\n",
                milestone, proc_pid(task->bsd_info), proc_name_address(task->bsd_info),
                nthread, info, base, slide), sizeof(line));

        for (j = 0; j < nthread; j++) {
            arm_saved_state_t *s;
            uint32_t fp;
            unsigned int nframe = 0;
            int n;

            thread = held[j];
            s = &thread->machine.user_regs;
            n = snprintf(line, sizeof(line),
                "STK M=%u pid=%d tid=%llx st=%x wev=%llx pc=%08x lr=%08x sp=%08x r7=%08x r0=%08x r1=%08x r2=%08x r3=%08x r12=%08x bt=",
                milestone, proc_pid(task->bsd_info), (unsigned long long)thread->thread_id,
                (unsigned int)thread->state, (unsigned long long)thread->wait_event,
                s->pc, s->lr, s->sp, s->r[7], s->r[0], s->r[1], s->r[2], s->r[3], s->r[12]);
            fp = s->r[7];
            while (n > 0 && (unsigned int)n < sizeof(line) - 12U && nframe < LEO_SS_FRAMES && fp) {
                uint32_t next, ret;
                if (!leo_ss_read32(pmap, fp, &next) || !leo_ss_read32(pmap, fp + 4U, &ret))
                    break;
                n += snprintf(line + n, sizeof(line) - n, "%s%08x", nframe ? "," : "", ret);
                nframe++;
                if (next <= fp)
                    break;
                fp = next;
            }
            if (n > 0 && (unsigned int)n < sizeof(line) - 1U) {
                line[n++] = '\n';
                line[n] = 0;
            }
            if (ok)
                ok = leo_ss_emit(emit, ctx, line, n, sizeof(line));
            thread_deallocate(thread);
        }
        task_deallocate(task);
    }
}

/* --- iOS 6 check-in bootstrap tracer ------------------------------------ *
 * backboardd releases SpringBoard via this chain (mapped in Hopper, all in
 * backboardd's own __TEXT, iOS 6 RELEASE build):
 *   main -> dispatch_async("com.apple.backboardd.migration",
 *             MIGBLK: [sentinel resumeServer]; dispatch_after(NOW, q, BOOTBLK))
 *   BOOTBLK: [[BKSystemAppSentinel sharedInstance] bootstrapSystemApp]
 *            -> lock_bootstrapEmbedded -> (find PurpleSystemAppPort job, send
 *               "you can start" to SpringBoard's queued check-in port)
 *   lock_systemAppIsWaiting = the handler that runs when SpringBoard checks in.
 * One-shot marker per function: the first time a return address on backboardd's
 * user r7 frame-chain lands inside one, print one SD-log line (printf is spooled
 * to IOS7/BOOTLOG8.BIN like the PROC/IOS6UIO lines).  This pinpoints exactly
 * where the chain stops.  Read-only, resident pages only, nothing written, no
 * protection disabled, no bypass.  backboardd is identified by name (robust to
 * execve vs posix_spawn); ASLR handled via dyld_all_image_infos base; Thumb bit
 * masked.                                                                    */

#define LEO_CHK_TEXT_VMADDR 0x1000U
#define LEO_CHK_SCAN_CAP    400000U   /* bound per-syscall overhead on a long run */

struct leo_chk_fn { const char *name; uint32_t lo; uint32_t hi; uint32_t hit; };
static struct leo_chk_fn leo_chk_fns[6] = {
    { "MIGBLK_resumeServer_dispatcher", 0x2518U, 0x2560U, 0U }, /* migration-queue block ran */
    { "BOOTBLK_bootstrap_dispatched",   0x2560U, 0x25d8U, 0U }, /* dispatch_after fired      */
    { "resumeServer",                   0x214b8U,0x2150cU,0U },
    { "lock_systemAppIsWaiting",        0x27908U,0x27a3cU,0U }, /* SpringBoard check-in seen */
    { "bootstrapSystemApp",             0x274c4U,0x27520U,0U },
    { "lock_bootstrapEmbedded",         0x27660U,0x27908U,0U }, /* release reached (terminal)*/
};
static uint32_t leo_chk_base;   /* cached runtime __TEXT base (ASLR)   */
static uint32_t leo_chk_scans;  /* backboardd scans performed          */
static volatile uint32_t leo_chk_done;

void ios6leo_checkin_probe(void);
void ios6leo_checkin_probe(void)
{
    thread_t self;
    task_t   task;
    const char *nm;
    pmap_t   pmap;
    arm_saved_state_t *s;
    uint32_t base, fp, info, array = 0;
    int depth, i;

    if (leo_chk_done)
        return;
    self = current_thread();
    task = self ? self->task : NULL;
    if (!task || !task->bsd_info || !task->map)
        return;
    nm = proc_name_address(task->bsd_info);
    if (!nm || strncmp(nm, "backboardd", 11))          /* exact: backboardd\0  */
        return;
    if (++leo_chk_scans > LEO_CHK_SCAN_CAP) {           /* stop scanning later  */
        leo_chk_done = 1U;
        return;
    }
    pmap = vm_map_pmap(task->map);
    if (!pmap)
        return;

    base = leo_chk_base;
    if (!base) {
        info = (uint32_t)task->all_image_info_addr;   /* dyld_all_image_infos */
        if (!info || !leo_ss_read32(pmap, info + 8U, &array) || !array)
            return;
        if (!leo_ss_read32(pmap, array, &base) || !base)
            return;                                    /* dyld not ready yet   */
        leo_chk_base = base;
    }

    s = &self->machine.user_regs;
    fp = s->r[7];
    for (depth = 0; depth < 24 && fp; depth++) {
        uint32_t next, ret, a;
        if (!leo_ss_read32(pmap, fp, &next) || !leo_ss_read32(pmap, fp + 4U, &ret))
            break;
        ret &= ~1U;                                    /* strip Thumb bit      */
        if (ret >= base) {
            a = ret - base + LEO_CHK_TEXT_VMADDR;       /* runtime -> static    */
            for (i = 0; i < 6; i++) {
                if (!leo_chk_fns[i].hit &&
                    a >= leo_chk_fns[i].lo && a < leo_chk_fns[i].hi) {
                    leo_chk_fns[i].hit = 1U;
                    printf("LEOCHK %s reached pid=%d tid=%llx base=%08x ret=%08x\n",
                           leo_chk_fns[i].name, proc_pid(task->bsd_info),
                           (unsigned long long)self->thread_id, base, ret);
                }
            }
        }
        if (next <= fp)
            break;
        fp = next;
    }
    if (leo_chk_fns[3].hit)               /* run9: keep watching until the check-in reply runs */
        leo_chk_done = 1U;
}

/* --- run6 caller attribution ---------------------------------------------- *
 * Who issued a VM operation: the current thread's saved user pc/lr/sp/r7/r12
 * (r12 = BSD syscall number or negative Mach trap number on entry) and its r7
 * frame chain. Frame words are read through the task's pmap from resident
 * pages only (no fault, no VM map lock), so this is safe from vm_map_delete,
 * which runs with the map locked. Read-only.                                 */
uint32_t ios6leo_kobj_msgid;   /* MIG msgid being serviced by ipc_kobject_server */

void ios6leo_user_ctx(uint32_t out[5]);
void ios6leo_user_ctx(uint32_t out[5])
{
    thread_t self = current_thread();
    arm_saved_state_t *s;

    out[0] = out[1] = out[2] = out[3] = out[4] = 0;
    if (!self)
        return;
    s = &self->machine.user_regs;
    out[0] = s->pc;
    out[1] = s->lr;
    out[2] = s->sp;
    out[3] = s->r[7];
    out[4] = s->r[12];
}

/* run16: no-fault sender image metadata for symbolizing an abort stack. */
void ios6leo_user_images(uint32_t out[2]);
void ios6leo_user_images(uint32_t out[2])
{
    thread_t self = current_thread();
    uint32_t info, array = 0;
    pmap_t pmap;
    out[0] = out[1] = 0;
    if (!self || !self->task || !self->task->map) return;
    pmap = vm_map_pmap(self->task->map);
    info = (uint32_t)self->task->all_image_info_addr;
    if (!info || info > 0xffffffffU - 80U) return;
    if (leo_ss_read32(pmap, info + 8U, &array) && array)
        (void)leo_ss_read32(pmap, array, &out[0]);
    (void)leo_ss_read32(pmap, info + 80U, &out[1]);
}

unsigned int ios6leo_user_bt(uint32_t *out, unsigned int max);
unsigned int ios6leo_user_bt(uint32_t *out, unsigned int max)
{
    thread_t self = current_thread();
    task_t task;
    pmap_t pmap;
    uint32_t fp;
    unsigned int n = 0;

    if (!self || !(task = self->task) || !task->map)
        return 0;
    pmap = vm_map_pmap(task->map);
    fp = self->machine.user_regs.r[7];
    while (n < max && fp) {
        uint32_t next, ret;
        if (!leo_ss_read32(pmap, fp, &next) || !leo_ss_read32(pmap, fp + 4U, &ret))
            break;
        out[n++] = ret;
        if (next <= fp)
            break;
        fp = next;
    }
    return n;
}

#endif /* BOARD_CONFIG_QSD8250_LEO */
