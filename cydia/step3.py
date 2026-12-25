"""step3.py [write [my-lock] | undo [my-lock] | compile DIR]   addition to step2 (which is in the tree already). Without a word: check only.
HFS+ writes the catalog entry of a new file at once but keeps its contents in memory until somebody calls sync() or fsync();
until then the entry says 0 bytes. Nothing here calls sync() from time to time, so a picture that is minutes old
is empty after a pulled battery. With leo_persist=1 the file system now hands over its contents
 - every 30 s,
 - 3 s after a file under Media/DCIM was written or moved there, and then the commit begins at once,
 - when the screen goes dark (step2),
 - when the power key has been down for 3 s, alone or with Home: before leo_boot_off or the restart comes. The key's own time
   is used for it; switching off waits at most 1 s for the card (3 s without leo_persist), and for nothing if the phone hangs.
The serial command for leo_persist also shows how much was written to the card. Does nothing without leo_persist=1.
Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours."""
import os
import subprocess
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
X = W + r'\xnu-hd2\xnu'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
F, PE, VN, VS = A + r'\IOS6LeoPersist.h', X + r'\pexpert\arm\pe_qsd8250_leo.c', X + r'\bsd\vfs\vfs_vnops.c', X + r'\bsd\vfs\vfs_syscalls.c'
EDITS = [
    (F, 'static volatile uint32_t persistSoon;\n',
     'static volatile uint32_t persistSoon,persistFast,persistSyncs,persistSyncWorst;\n'
     'extern "C" volatile unsigned int leo_persist_ask,leo_persist_new; /* the power key is being held; a file was written under Media/DCIM */\n'),
    (F, 'int was=0;unsigned tick=0;uint64_t seen=0;\n',
     'int was=0;unsigned tick=0;uint64_t seen=0;UInt64 last=mach_absolute_time(),picture=0;\n'),
    (F, '  if(dark&&!was){(void)sync(0,0,0);IOSleep(1000);persistSoon=1;}\n',
     '''  /* Also every 30 s: HFS keeps the contents of new files in memory until a sync,
   * and their catalog entries say 0 bytes until then. Pictures do not wait for
   * that, nor does a power key that is being held. */
  const UInt64 now=mach_absolute_time();const bool asked=leo_persist_ask!=0;
  if(asked)leo_persist_ask=0;
  if(leo_persist_new){leo_persist_new=0;if(!picture)picture=now;}
  const bool soon=asked||(dark&&!was)||(picture&&now-picture>=3U*PERSIST_SECOND);
  if(soon||now-last>=30U*PERSIST_SECOND){
   if(soon)picture=0;
   (void)sync(0,0,0);last=mach_absolute_time();persistSyncs++;
   const uint32_t ms=(uint32_t)((last-now)/1000000ULL);if(ms>persistSyncWorst)persistSyncWorst=ms;
   if(soon){
    IOSleep(asked?300:1000);
    IOLockLock(f->mutex);persistSoon=1;if(asked)persistFast=1;IOLockWakeup(f->mutex,&f->persist->work,false);IOLockUnlock(f->mutex);
   }
  }
'''),
    (F, '  if(r==LEO_PERSIST_IDLE||r==LEO_PERSIST_IO){\n', '  if(r==LEO_PERSIST_IDLE||r==LEO_PERSIST_IO){\n   if(!persistSoon)persistFast=0;\n'),
    (F, '  if(!s->waiting&&!s->flush){\n   const uint32_t pause', '  if(!s->waiting&&!s->flush&&!persistFast){\n   const uint32_t pause'),
    (F, 'waits=%u worst %u ms, sealed-file writes refused=%u\\n",', 'waits=%u worst %u ms, sealed-file writes refused=%u\\n"\n  "written to the card %u KiB, syncs %u, longest %u ms\\n",'),
    (F, '  (unsigned)s->waitWorstMs,(unsigned)s->guardHits);\n', '  (unsigned)s->waitWorstMs,(unsigned)s->guardHits,(unsigned)(s->cardBytes>>10),(unsigned)persistSyncs,(unsigned)persistSyncWorst);\n'),
    # ---- the power key, in the timer interrupt: only a word is set ----
    (PE, 'static unsigned int leo_continuation_active; /* defined below */\n',
     'volatile unsigned int leo_persist_ask,leo_persist_new; /* for the storage thread (IOS6LeoPersist.h) */\nextern int ios6leo_persist_on(void);\n'
     'static unsigned int leo_continuation_active; /* defined below */\n'),
    (PE, ' step=leo_boot_off_step(&leo_off,ticks,raw,leo_graphics_owner?10U:5U);\n', ''' step=leo_boot_off_step(&leo_off,ticks,raw,leo_graphics_owner?10U:5U);
 /* Held for 3 s, with Home or without: the storage begins to save now, beside the count. */
 {
  static unsigned int since,asked;
  if(!leo_off.down){since=ticks;asked=0;}
  else if(!asked && (unsigned int)(ticks-since)>=3U*LEO_OFF_SECOND){asked=1;leo_persist_ask=1;}
 }
'''),
    (PE, '(unsigned int)(ticks-dueAt)<3U*LEO_OFF_SECOND)return;', '(unsigned int)(ticks-dueAt)<(ios6leo_persist_on()?1U:3U)*LEO_OFF_SECOND)return;'),
    # ---- new pictures ----
    (VN, 'static int vn_closefile(struct fileglob *fp, vfs_context_t ctx);\n', '''#if defined(BOARD_CONFIG_QSD8250_LEO)
/* leo_persist=1: a file under Media/DCIM was written; the storage thread saves it soon. */
void ios6leo_persist_picture(vnode_t vp);
void
ios6leo_persist_picture(vnode_t vp)
{
	extern volatile unsigned int leo_persist_new;
	extern int ios6leo_persist_on(void);
	static const char dcim[] = "/private/var/mobile/Media/DCIM";
	char path[160];
	int len = sizeof(path);

	if (vp != NULLVP && ios6leo_persist_on() && vn_getpath(vp, path, &len) == 0 && strncmp(path, dcim, sizeof(dcim) - 1) == 0)
		leo_persist_new = 1;
}
#endif

static int vn_closefile(struct fileglob *fp, vfs_context_t ctx);
'''),
    (VN, '\terror = VNOP_CLOSE(vp, flags, ctx);\n\n#if CONFIG_FSE\n', '''\terror = VNOP_CLOSE(vp, flags, ctx);

#if defined(BOARD_CONFIG_QSD8250_LEO)
	if (flags & FWASWRITTEN)
		ios6leo_persist_picture(vp);
#endif
#if CONFIG_FSE
'''),
    (VS, '\n\t/* call out to allow 3rd party notification of rename. \n', '''
#if defined(BOARD_CONFIG_QSD8250_LEO)
	{
		extern void ios6leo_persist_picture(vnode_t);
		ios6leo_persist_picture(tdvp);	/* moved into Media/DCIM? */
	}
#endif
	/* call out to allow 3rd party notification of rename.\x20
'''),
]


def changed(texts, undo):
    texts = dict(texts)
    for path, old, new in reversed(EDITS) if undo else EDITS:
        a, b = (new.encode(), old.encode()) if undo else (old.encode(), new.encode())
        if texts[path].count(a) != 1 or not undo and texts[path].count(b):
            sys.exit('NOTHING WRITTEN: no single match in %s for %r' % (os.path.basename(path), old[:60]))
        texts[path] = texts[path].replace(a, b)
    return texts


a = sys.argv[1:]
now = {}
for path in (F, PE, VN, VS):
    with open(path, 'rb') as f:
        now[path] = f.read()
new = changed(now, a[:1] == ['undo'])
print('all %d places found in %d files' % (len(EDITS), len(new)))
if a[:1] == ['compile']:
    out = os.path.abspath(a[1])
    os.makedirs(out, exist_ok=True)
    assert changed(new, True) == now
    for path in (A + r'\IOS7LeoHFSFile.cpp', A + r'\leo_persist.c', A + r'\leo_persist.h'):
        with open(path, 'rb') as f:
            new[path] = f.read()
    for path, data in new.items():
        with open(os.path.join(out, os.path.basename(path)), 'wb') as f:
            f.write(data)
    src = open(W + r'\cydia\check.py', encoding='utf-8').read()       # its compiler line, without its apply step
    step = "subprocess.run([sys.executable, '-B', W + r'\\cydia\\apply.py', 'out', out], check=True)\n"
    more = "('kern_exec.c', 'bsd', X + r'\\bsd\\kern')"
    assert src.count(step) == 1 and src.count(more) == 1
    src = src.replace(step, '').replace(more, more + ", ('vfs_vnops.c', 'bsd', X + r'\\bsd\\vfs'), ('vfs_syscalls.c', 'bsd', X + r'\\bsd\\vfs'), "
                                        "('pe_qsd8250_leo.c', 'pexpert', X + r'\\pexpert\\arm')")
    src = src.replace("'-DBSD_KERNEL_PRIVATE',", "'-DBSD_KERNEL_PRIVATE', '-DABSOLUTETIME_SCALAR_TYPE=1',")
    src = src.replace("    if part == 'bsd':\n        cmd += ['-I'", "    if part == 'pexpert':                                # its own headers bring NULL in the real build\n        cmd += ['-DPEXPERT_KERNEL_PRIVATE', '-DNULL=0', '-w']\n    if part == 'bsd':\n        cmd += ['-I'")
    sys.argv = ['check.py', out, 'IOS7LeoHFSFile.cpp', 'vfs_vnops.c', 'vfs_syscalls.c', 'pe_qsd8250_leo.c']
    exec(compile(src, W + r'\cydia\check.py', 'exec'), {'__file__': W + r'\cydia\check.py', '__name__': '__main__'})
elif a[:1] in (['write'], ['undo']):
    if os.path.exists(W + r'\out\BUILD.lock') and a[1:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
    for path, data in new.items():
        with open(path, 'wb') as f:
            f.write(data)
    print('UNDONE' if a[0] == 'undo' else 'WRITTEN')
