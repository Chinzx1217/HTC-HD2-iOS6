"""step2.py [write [my-lock] | undo [my-lock] | compile DIR]   additions to leo_persist in the kernel tree. Without a word: check only.
 1. "NOSTORE" (a folder, or a file NOSTORE / NOSTORE.TXT) in the card's ios6 folder: the phone starts without HD2DATA.BIN, as today, and never writes to it.
    Made and deleted in Windows. It counts for every start until it is deleted (the kernel cannot delete it).
 2. When the screen goes dark, the file system hands over what it still holds and the next commit begins at once, not after 5 to 30 s.
Both do nothing without leo_persist=1. Refuses while out\\BUILD.lock exists; `my-lock` = the lock is yours.
 compile DIR only-files = just the changed files, for tests on the PC."""
import os
import subprocess
import sys

W = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
X = W + r'\xnu-hd2\xnu'
A = X + r'\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform'
F, HFS, E, H, UTIL = A + r'\IOS6LeoPersist.h', A + r'\IOS7LeoHFSFile.cpp', A + r'\leo_persist.c', A + r'\leo_persist.h', X + r'\bsd\hfs\hfs_vfsutils.c'
EDITS = [
    (F, '/* While the read-ahead of start() is still there:', '''/* NOSTORE in the ios6 folder, made on the PC: start without HD2DATA.BIN, until
 * it is deleted. File or folder, with or without .TXT, empty or not: whatever
 * is not "no such name" counts, so a doubt never leads to the storage. */
static bool persistForbidden(const fl32_io *io,const fl32_limits *limits,fl32_work *w,const uint8_t *dir,LeoPersistState *s)
{
 static const uint8_t name[2][11]={{'N','O','S','T','O','R','E',' ',' ',' ',' '},{'N','O','S','T','O','R','E',' ','T','X','T'}};
 for(unsigned i=0;i<2;++i){
  uint32_t count=0,sectors=0;
  if(fl32_locate_file(io,limits,w,dir,name[i],s->area,IOS6_LEO_PERSIST_AREAS,&count,&sectors)!=FL32_NOT_FOUND)return true;
 }
 return false;
}
/* The screen went dark: a pulled battery is near. The file system hands over
 * what it holds; the writer then does not wait for its timers. */
static volatile uint32_t persistSoon;
extern "C" int sync(void *,void *,int32_t *);
extern "C" int ios6leo_display_is_dark(void);
/* Normally every free block of HFS has a slot waiting in HD2DATA.BIN. When large
 * files of ROOTFS.HFS were deleted or replaced that is not so any more. HFS may
 * then take any free block, so it is offered no more than there are slots:
 * apps are told "full" in time. In pages of 4 KiB, 0xffffffff = no limit. */
static volatile uint32_t persistTight;
static uint32_t persistRoom(const leo_persist *p)
{
 uint32_t margin=p->super.slots>>4;const uint32_t room=p->free_slots;
 if(margin<4096U)margin=4096U;if(margin>16384U)margin=16384U;
 margin+=p->open_pages+p->sealed_pages+p->keep;
 return room>margin?room-margin:0U;
}
extern "C" uint32_t ios6leo_persist_room(void){return persistTight&&persistOwner?persistOwner->persistFree():0xffffffffU;}
uint32_t IOS7LeoHFSFile::persistFree()const{return persistRoom(&persist->p);}
void IOS7LeoHFSFile::persistCount(UInt8 *b)
{
 #define PERSIST_BE(p) ((uint32_t)(p)[0]<<24|(uint32_t)(p)[1]<<16|(uint32_t)(p)[2]<<8|(p)[3])
 leo_persist *p=&persist->p;uint32_t per,total,first=0,none=0,start[8],blocks[8];
 IOLockLock(mutex);int r=leo_persist_read(p,2,1,b);IOLockUnlock(mutex);
 per=PERSIST_BE(b+40)>>12;total=PERSIST_BE(b+44);
 if(r||!per||per>16U||(uint64_t)per*total>p->super.volume_pages)return;
 for(unsigned i=0;i<8;++i){start[i]=PERSIST_BE(b+128+i*8);blocks[i]=PERSIST_BE(b+132+i*8);}
 for(unsigned i=0;i<8;++i)for(uint32_t at=start[i]*per,end=at+blocks[i]*per;at<end&&first<total;++at,first+=32768U){
  IOLockLock(mutex);r=leo_persist_read(p,at*8U,8,b);
  if(!r)for(uint32_t k=0;k<32768U&&first+k<total;++k)if(!(b[k>>3]>>(7U-(k&7U))&1U))for(uint32_t j=0;j<per;++j)if(!p->map[(first+k)*per+j])none++;
  IOLockUnlock(mutex);if(r)return;
 }
 #undef PERSIST_BE
 if(first<total)return;
 IOLockLock(mutex);const uint32_t room=persistRoom(p);IOLockUnlock(mutex);
 const uint32_t tight=none>room;
 if(tight!=persistTight)IOLog("Leo persist: %u MiB of new blocks, room for %u MiB: free space is %s\\n",(unsigned)(none>>8),(unsigned)(room>>8),tight?"limited":"not limited");
 persistTight=tight;
}
void IOS7LeoHFSFile::persistDarkThread(void *owner,wait_result_t)
{
 IOS7LeoHFSFile *f=(IOS7LeoHFSFile *)owner;UInt8 *b=(UInt8 *)IOMalloc(4096);int was=0;unsigned tick=0;uint64_t seen=0;
 for(;;){
  if(!ios6leo_springboard_starts()){IOSleep(500);continue;}
  const int dark=ios6leo_display_is_dark();
  if(dark&&!was){(void)sync(0,0,0);IOSleep(1000);persistSoon=1;}
  was=dark;
  if(b&&!(tick++%120U)&&f->persist->p.writes!=seen){seen=f->persist->p.writes;f->persistCount(b);}
  IOSleep(500);
 }
}
/* While the read-ahead of start() is still there:'''),
    (F, '  int r=fl32_locate_file(io,&limits,w,dir,name,s->area,IOS6_LEO_PERSIST_AREAS,&count,&sectors);\n',
     '  const bool forbidden=persistForbidden(io,&limits,w,dir,s);\n'
     '  int r=forbidden?FL32_NOT_FOUND:fl32_locate_file(io,&limits,w,dir,name,s->area,IOS6_LEO_PERSIST_AREAS,&count,&sectors);\n'),
    (F, '  if(r==FL32_OK){s->areas=count;s->sectors=sectors;persist=s;s=0;}\n',
     '  if(forbidden){persistResult=LEO_PERSIST_OFF;IOLog("Leo persist: NOSTORE is on the card, HD2DATA.BIN is left alone; changes stay in RAM\\n");}\n'
     '  else if(r==FL32_OK){s->areas=count;s->sectors=sectors;persist=s;s=0;}\n'),
    (F, '"switched off for one start"', '"switched off from the PC"'),
    (F, '   else{persistOwner=0;cowReady=false;r=LEO_PERSIST_BUSY;}\n',
     '   else{persistOwner=0;cowReady=false;r=LEO_PERSIST_BUSY;}\n'
     '   if(r==LEO_PERSIST_OK&&kernel_thread_start_priority(persistDarkThread,this,IOS6_LEO_BACKGROUND_THREAD_PRIORITY,&t)==KERN_SUCCESS)thread_deallocate(t);\n'),
    (F, '  s->p.page_count=pages;s->p.hash_size', '  s->p.keep=PERSIST_KEEP;s->p.page_count=pages;s->p.hash_size'),
    (F, 'PERSIST_RAM_MIN=512U };', 'PERSIST_RAM_MIN=512U, PERSIST_KEEP=4096U /* 16 MiB */ };'),
    (F, '  const uint64_t commits=p->commits;\n', '  if(!p->reserve&&ios6leo_springboard_starts())p->reserve=p->keep;   /* the journal has been played back */\n  const uint64_t commits=p->commits;\n'),
    (F, ' if(guarded)IOLog(', ' if(result==kIOReturnNoSpace)IOLog("Leo persist: HD2DATA.BIN is full, nothing more is taken until the next start\\n");\n if(guarded)IOLog('),
    (F, '  if(!p->sealing&&dirty&&(s->flush||now', '  if(!dirty)persistSoon=0;\n  if(!p->sealing&&dirty&&(s->flush||persistSoon||now'),
    (F, 'if(leo_persist_seal(p)==LEO_PERSIST_OK){s->firstDirty=0;', 'if(leo_persist_seal(p)==LEO_PERSIST_OK){persistSoon=0;s->firstDirty=0;'),
    (HFS, 'void persistLoop();\n', 'void persistLoop();\n static void persistDarkThread(void *,wait_result_t);void persistCount(UInt8 *);\n'),
    (HFS, 'void persistFlush();', 'void persistFlush();uint32_t persistFree()const;'),
    # ---- the engine: some slots stay for changes of what is there already, and after the first "full" nothing more is taken ----
    (H, 'sealing, sealed_flags, flags, broken;\n', 'sealing, sealed_flags, flags, broken;\n\tuint32_t keep;                        /* set by the caller: slots only for pages that are in the overlay already; more than page_count */\n\tuint32_t full, reserve;               /* reserve: keep, from leo_persist_settled() on; 0 while a journal is played back */\n'),
    (E, '\tp->flags = s->flags;\n\tif (mode', '\tp->flags = s->flags;\n\tp->full = p->reserve = 0;\n\tif (mode'),
    (E, '\tmemset(&c, 0, sizeof(c));\n\treturn write_control(p, &c);\n', '\tmemset(&c, 0, sizeof(c));\n\tp->reserve = p->keep;\n\treturn write_control(p, &c);\n'),
    (E, '\tif (p->broken) return LEO_PERSIST_IO;\n\tif (guarded(p, page))', '\tif (p->broken || p->full) return LEO_PERSIST_IO;\n\tif (guarded(p, page))'),
    (E, '\t\tif (p->free_slots <= p->open_pages + p->sealed_pages)\n\t\t\treturn p->sealing || p->change_count || p->open_pages ? LEO_PERSIST_BUSY : LEO_PERSIST_FULL;\n',
     '''\t\tif (p->free_slots <= p->open_pages + p->sealed_pages + (p->map[page] ? 0U : p->reserve)) {
\t\t\tif (p->sealing || p->change_count || p->open_pages) return LEO_PERSIST_BUSY;
\t\t\t/* A refused block must not be followed by a journal header that calls it done. */
\t\t\tp->full = 1;
\t\t\treturn LEO_PERSIST_FULL;
\t\t}
'''),
    (UTIL, '\t\tfreeblks -= loanblks;\n\telse\n\t\tfreeblks = 0;\n', '''\t\tfreeblks -= loanblks;
\telse
\t\tfreeblks = 0;
#if defined(BOARD_CONFIG_QSD8250_LEO)
\t{
		extern uint32_t ios6leo_persist_room(void);	/* leo_persist=1: 4 KiB pages HD2DATA.BIN still takes */
		u_int32_t room = ios6leo_persist_room();
		if (room != 0xffffffff && hfsmp->hfs_raw_dev == rootdev)
			freeblks = MIN(freeblks, room / (hfsmp->blockSize / 4096));
	}
#endif
'''),
]


def changed(texts, undo):
    texts = dict(texts)
    for path, old, new in reversed(EDITS) if undo else EDITS:
        a, b = (x.encode() for x in ((new, old) if undo else (old, new)))
        if texts[path].count(a) != 1 or not undo and texts[path].count(b):
            sys.exit('NOTHING WRITTEN: no single match in %s for %r' % (os.path.basename(path), old[:60]))
        texts[path] = texts[path].replace(a, b)
    return texts


a = sys.argv[1:]
now = {}
for path in (F, HFS, E, H, UTIL):
    with open(path, 'rb') as f:
        now[path] = f.read()
new = changed(now, a[:1] == ['undo'])
print('all %d places found in %d files' % (len(EDITS), len(new)))
if a[:1] == ['compile']:
    out = os.path.abspath(a[1])
    os.makedirs(out, exist_ok=True)
    assert changed(new, True) == now
    for path, data in new.items():
        with open(os.path.join(out, os.path.basename(path)), 'wb') as f:
            f.write(data)
    if a[2:] == ['only-files']:
        sys.exit()
    src = open(W + r'\cydia\check.py', encoding='utf-8').read()       # its compiler line, without its apply step
    step = "subprocess.run([sys.executable, '-B', W + r'\\cydia\\apply.py', 'out', out], check=True)\n"
    more = "('kern_exec.c', 'bsd', X + r'\\bsd\\kern')"
    assert src.count(step) == 1 and src.count(more) == 1
    src = src.replace(step, '').replace(more, more + ", ('hfs_vfsutils.c', 'bsd', X + r'\\bsd\\hfs')")
    src = src.replace("'-DBSD_KERNEL_PRIVATE',", "'-DBSD_KERNEL_PRIVATE', '-DABSOLUTETIME_SCALAR_TYPE=1',")
    sys.argv = ['check.py', out, 'leo_persist.c', 'IOS7LeoHFSFile.cpp', 'hfs_vfsutils.c']
    exec(compile(src, W + r'\cydia\check.py', 'exec'), {'__file__': W + r'\cydia\check.py', '__name__': '__main__'})
elif a[:1] in (['write'], ['undo']):
    if os.path.exists(W + r'\out\BUILD.lock') and a[1:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock exists')
    for path, data in new.items():
        with open(path, 'wb') as f:
            f.write(data)
    print('UNDONE' if a[0] == 'undo' else 'WRITTEN')
