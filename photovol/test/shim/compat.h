/* Just enough of the kernel to compile the unchanged bsd/vfs/vfs_journal.c on the PC (its own #else branch includes this file).
 * One thread: a "kernel thread" runs at once, and sleeping means that some of the writes under way get done. */
#ifndef PV_COMPAT_H
#define PV_COMPAT_H
#include <stdint.h>
#include <stddef.h>
#include <strings.h>
typedef int32_t daddr32_t;
typedef int64_t pv_daddr64;
#define daddr64_t pv_daddr64
typedef int errno_t;
typedef uint32_t boolean_t;
typedef uintptr_t vm_offset_t;
typedef void *thread_t;
typedef void (*thread_continue_t)(void *, int);
#define TRUE 1
#define FALSE 0
#ifndef __unused
#define __unused __attribute__((unused))
#endif
#define __private_extern__ extern
#define __CAST_AWAY_QUALIFIER(v, q, t) ((t)(uintptr_t)(v))
#undef PAGE_SIZE
#define PAGE_SIZE 4096
#define THREAD_NULL ((thread_t)0)
#define JOURNALING 1

typedef struct { int held; } lck_mtx_t, lck_rw_t;
typedef int lck_attr_t, lck_grp_attr_t, lck_grp_t;
void panic(const char *, ...) __attribute__((noreturn, format(printf, 1, 2)));
#define lck_attr_alloc_init() ((lck_attr_t *)0)
#define lck_grp_attr_alloc_init() ((lck_grp_attr_t *)0)
#define lck_grp_alloc_init(n, a) ((lck_grp_t *)0)
#define lck_mtx_init(l, g, a) ((void)(g), (void)(a), (l)->held = 0)
#define lck_mtx_lock(l) do { if ((l)->held) panic("a lock is taken twice, line %d", __LINE__); (l)->held = 1; } while (0)
#define lck_mtx_unlock(l) do { if (!(l)->held) panic("a free lock is given back, line %d", __LINE__); (l)->held = 0; } while (0)
#define lck_rw_init(l, g, a) lck_mtx_init(l, g, a)
#define lck_rw_lock_exclusive(l) lck_mtx_lock(l)
#define lck_rw_unlock_exclusive(l) lck_mtx_unlock(l)
#define lck_rw_lock_shared(l) lck_mtx_lock(l)
#define lck_rw_unlock_shared(l) lck_mtx_unlock(l)

#define PRIBIO 0
void pv_sleep(void);
#define msleep(c, l, p, n, t) ((l)->held = 0, pv_sleep(), (l)->held = 1)
#define tsleep(c, p, n, t) pv_sleep()
#define wakeup(c) ((void)(c))
#define current_thread() ((thread_t)1)
#define kernel_thread_start(f, a, t) ((void)(t), ((void (*)(void *))(uintptr_t)(f))(a))
#define thread_deallocate(t) ((void)(t))
#define thread_terminate(t) ((void)(t))
#define IOPOL_PASSIVE 0
#define proc_apply_thread_selfdiskacc(p) ((void)0)
extern uint64_t mem_size;

#define kernel_map 0
#define M_TEMP 0
#define M_WAITOK 0
#define M_JNL_JNL 0
#define M_JNL_TR 0
void *pv_alloc(size_t);
void pv_free(void *);
#define kmem_alloc(m, p, s) ((*(p) = (vm_offset_t)pv_alloc(s)) == 0)
#define kmem_alloc_kobject(m, p, s) kmem_alloc(m, p, s)
#define kmem_free(m, p, s) ((void)(s), pv_free((void *)(p)))
#define kalloc(s) pv_alloc(s)
#define kfree(p, s) pv_free(p)
#define MALLOC(p, t, s, ty, f) ((p) = (t)pv_alloc(s))
#define FREE(p, t) pv_free(p)
#define MALLOC_ZONE(p, t, s, ty, f) ((p) = (t)pv_alloc(s))
#define FREE_ZONE(p, s, t) pv_free(p)

struct vfs_context { thread_t vc_thread; void *vc_ucred; };
typedef struct vfs_context *vfs_context_t;
#define vfs_context_kernel() ((vfs_context_t)0)
#define NOCRED 0
#define FSCRED 0
#undef FWRITE
#define FWRITE 2
#undef errno
#define jnl_kdebug 0
struct vnode { const char *name; };
typedef struct vnode *vnode_t;
#define vnode_name(v) ((v)->name)
#define vfs_addname(n, l, h, f) (n)
#define vfs_removename(n) ((void)(n))
#define vnode_ref(v) ((void)(v))
#define vnode_rele_ext(v, f, d) ((void)(v))
#define vnode_startwrite(v) ((void)(v))

enum { B_READ = 1, B_ASYNC = 2, B_META = 4, B_DELWRI = 8, B_LOCKED = 16, B_NORELSE = 32, B_INVAL = 64, B_SHADOW = 128 };
#define BLK_META 0
#define BAC_REMOVE 0
struct buf {
	int flags, b_shadow_ref, error;
	vnode_t vp;
	daddr64_t blkno, lblkno;
	uint32_t size, count;
	char *data;
	void (*filter)(struct buf *, void *);
	void *filter_arg;
	struct buf *next;
};
typedef struct buf *buf_t;
#define buf_flags(b) ((b)->flags)
#define buf_setflags(b, f) ((b)->flags |= (f))
#define buf_clearflags(b, f) ((b)->flags &= ~(f))
#define buf_size(b) ((b)->size)
#define buf_count(b) ((b)->count)
#define buf_vnode(b) ((b)->vp)
#define buf_blkno(b) ((b)->blkno)
#define buf_lblkno(b) ((b)->lblkno)
#define buf_dataptr(b) ((uintptr_t)(b)->data)
#define buf_setsize(b, n) ((b)->size = (uint32_t)(n))
#define buf_setcount(b, n) ((b)->count = (uint32_t)(n))
#define buf_setdataptr(b, p) ((b)->data = (char *)(p))
#define buf_setblkno(b, n) ((b)->blkno = (n))
#define buf_setlblkno(b, n) ((b)->lblkno = (n))
#define buf_markfua(b) ((void)(b))
#define buf_markclean(b) ((b)->flags &= ~B_DELWRI)
#define buf_markinvalid(b) ((b)->flags |= B_INVAL)
#define buf_shadow(b) ((b)->flags & B_SHADOW)
#define buf_acquire(b, f, s, t) 0
#define buf_drop(b) ((void)(b))
#define buf_biowait(b) ((b)->error)
buf_t alloc_io_buf(vnode_t, int);
void free_io_buf(buf_t);
void buf_brelse(buf_t);
void buf_bdwrite(buf_t);
void buf_bawrite(buf_t);
int buf_meta_bread(vnode_t, daddr64_t, int, void *, buf_t *);
buf_t buf_getblk(vnode_t, daddr64_t, int, int, int, int);
buf_t buf_create_shadow_priv(buf_t, boolean_t, uintptr_t, void *, void *);
void buf_setfilter(buf_t, void (*)(buf_t, void *), void *, void (**)(buf_t, void *), void **);
int VNOP_BWRITE(buf_t);
int VNOP_STRATEGY(buf_t);
int VNOP_IOCTL(vnode_t, unsigned long, void *, int, vfs_context_t);
#define VNOP_BLKTOOFF(v, l, o) (*(o) = 0, 1)
#define VNOP_BLOCKMAP(v, o, n, b, c, x, f, y) ((void)(o), *(b) = 0, *(c) = 0, 1)

#define OSAddAtomic(n, p) ((*(p) += (n)) - (n))
#define SYSCTL_DECL(x) struct pv_none
#define SYSCTL_NODE(...) struct pv_none
#define SYSCTL_INT(...) struct pv_none
#define SYSCTL_UINT(...) struct pv_none
#define DTRACE_IO1(n, t, a) ((void)0)
#define MAX_JOURNAL_SIZE 0x80000000U
#define DBG_JOURNAL_FLUSH 0
#define DBG_JOURNAL_TRIM_ADD 0
#define DBG_JOURNAL_TRIM_REMOVE 0
#define DBG_JOURNAL_TRIM_REMOVE_PENDING 0
#define DBG_JOURNAL_TRIM_REALLOC 0
#define DBG_JOURNAL_TRIM_FLUSH 0
#define DBG_JOURNAL_TRIM_UNMAP 0
/* the journal talks a lot while it replays */
extern int pv_loud;
#define printf(...) ((void)(pv_loud && fprintf(stderr, __VA_ARGS__)))
#endif
