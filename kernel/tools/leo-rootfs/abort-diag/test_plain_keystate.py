"""Execute the production provisioning/request policy; never authenticate a code.

The external VFS is unavailable on the host. Its checker is replaced at the
boundary; marker and directory validation and request dispatch remain real.
"""
from pathlib import Path
import subprocess
import tempfile
import unittest

ARM = Path(__file__).resolve().parents[3] / 'xnu/iokit/Drivers/KernelBuiltIn/ARM/AppleARMPlatform'


class PlainKeyStateTest(unittest.TestCase):
    def test_vfs_errors_mount_marker_and_resource_balance(self):
        text = (ARM / 'IOS6LeoPlainKeyState.cpp').read_text()
        policy = text.split('// HD2_PLAIN_KEY_POLICY_BEGIN\n', 1)[1].split('// HD2_PLAIN_KEY_POLICY_END', 1)[0]
        vfs = 'static int plain_getattr' + text.split('static int plain_getattr', 1)[1].split('class IOS6LeoPlainKeyState :', 1)[0]
        harness = r'''
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include <stdlib.h>
#include "IOS6LeoPlainKeyState.h"
typedef long long user_ssize_t; typedef uint64_t user_addr_t; typedef int vfs_context_t;
struct kauth_acl { unsigned acl_entrycount; };
struct timestamp { long tv_sec,tv_nsec; };
struct vnode_attr { unsigned va_uid,va_gid,va_mode,va_nlink; uint64_t va_data_size,va_fileid; struct timestamp va_modify_time,va_change_time; struct kauth_acl *va_acl; unsigned va_supported; };
struct vfsstatfs { char f_fstypename[8]; }; struct mount { unsigned flags; struct vfsstatfs fs; };
typedef struct mount *mount_t;
struct vnode { int type,refs,acl,error; struct vnode_attr attr; }; typedef struct vnode *vnode_t;
enum { VDIR=1,VREG=2,VLNK=3,UIO_READ=1,UIO_SYSSPACE=2,VNODE_READDIR_EXTENDED=8,ENOENT=2,EACCES=13 };
#define MNT_CPROTECT 0x80
#define MNT_IGNORE_OWNERSHIP 0x200000
#define VNODE_LOOKUP_NOFOLLOW 1
#define VNODE_LOOKUP_NOCROSSMOUNT 2
#define KAUTH_FILESEC_NOACL (~0U)
#define B_va_uid 1
#define B_va_gid 2
#define B_va_mode 4
#define B_va_nlink 8
#define B_va_data_size 16
#define B_va_acl 32
#define B_va_fileid 64
#define B_va_modify_time 128
#define B_va_change_time 256
#define VATTR_INIT(p) ((p)->va_supported=0)
#define VATTR_WANTED(p,f) ((void)(p))
#define VATTR_IS_SUPPORTED(p,f) ((p)->va_supported & B_##f)
#define major(x) ((unsigned)(x))
#define minor(x) 0U
static struct mount root_mount;
static struct vnode root, parent, marker, bag;
static vnode_t rootvnode=&root; static int rootdev=7;
static int cow=1,lookupError,readError,shortRead,bagsAbsent=1,dirError,dirEof=1,hasBag;
static int contexts,uioLive,aclLive,markerReads,createDuringProof;
static int extendedSecurity=1;
static const char *badLookup;
static char markerData[256];
static int ios7leo_cow_root_writable(unsigned a,unsigned b) { assert(a==7 && b==0); return cow; }
static vnode_t vfs_rootvnode(void) { root.refs++; return &root; }
static mount_t vnode_mount(vnode_t) { return &root_mount; }
static struct vfsstatfs *vfs_statfs(mount_t m) { return &m->fs; }
static unsigned vfs_flags(mount_t m) { return m->flags; }
int vfs_extendedsecurity(mount_t) { return extendedSecurity; }
static vfs_context_t vfs_context_kernel(void) { return 9; }
static vfs_context_t vfs_context_create(vfs_context_t c) { assert(c==9);contexts++;return 9; }
static void vfs_context_rele(vfs_context_t c) { assert(c==9);contexts--; }
static int vfs_context_ucred(vfs_context_t c) { assert(c==9);return 0; }
static int vfs_context_proc(vfs_context_t c) { assert(c==9);return 0; }
static int vnode_vtype(vnode_t p) { return p->type; }
static void vnode_put(vnode_t p) { assert(p->refs>0);p->refs--; }
static void kauth_acl_free(struct kauth_acl *p) { free(p);aclLive--; }
static int vnode_getattr(vnode_t p,struct vnode_attr *a,vfs_context_t c) {
 assert(c==9); if(p->error)return p->error; *a=p->attr; a->va_acl=0;
 if(p->acl){a->va_acl=(struct kauth_acl*)malloc(sizeof(*a->va_acl));a->va_acl->acl_entrycount=1;aclLive++;}
 return p->error;
}
static int vnode_lookup(const char *path,int flags,vnode_t *out,vfs_context_t c) {
 assert(c==9 && flags==3);
 if(badLookup && !strcmp(path,badLookup))return lookupError;
 vnode_t p=&parent;
 if(!strcmp(path,IOS6LEO_PLAIN_MARKER_PATH)) p=&marker;
 if(!strcmp(path,"/private/var/keybags") || !strcmp(path,"/private/var/Keybags")){
  if(bagsAbsent)return ENOENT;p=&bag;
 }
 *out=p;p->refs++;return 0;
}
static int vn_rdwr(int rw,vnode_t p,char *bytes,int count,long offset,int seg,int flags,int cred,int *resid,int proc) {
 assert(rw==UIO_READ && p==&marker && count==(int)sizeof(IOS6LEO_PLAIN_MARKER_CONTENT));
 assert(offset==0 && seg==UIO_SYSSPACE && flags==0 && cred==0 && proc==0);
 if(createDuringProof && ++markerReads==2){bagsAbsent=0;hasBag=1;}
 memcpy(bytes,markerData,count-1);*resid=shortRead?2:1;return readError;
}
struct uio { unsigned char *bytes; size_t size,resid; };typedef struct uio *uio_t;
static uio_t uio_create(int count,long off,int seg,int rw) {
 assert(count==1 && off==0 && seg==UIO_SYSSPACE && rw==UIO_READ);
 uioLive++;return (uio_t)calloc(1,sizeof(struct uio));
}
static int uio_addiov(uio_t u,user_addr_t b,size_t n) { assert(n==512);u->bytes=(unsigned char*)b;u->size=u->resid=n;return 0; }
static void dot(unsigned char *p,const char *name){memset(p,0,32);p[0]=1;p[16]=32;p[18]=(unsigned char)strlen(name);p[20]=4;memcpy(p+21,name,strlen(name)+1);}
static int VNOP_READDIR(vnode_t p,uio_t u,int flags,int *eof,int *entries,vfs_context_t c) {
 assert(p==&bag && c==9 && flags==VNODE_READDIR_EXTENDED);
 dot(u->bytes,".");dot(u->bytes+32,hasBag?"x.kb":"..");u->resid-=64;*entries=2;*eof=dirEof;return dirError;
}
static user_ssize_t uio_resid(uio_t u){return u->resid;}
static void uio_free(uio_t u){free(u);uioLive--;}
''' + policy + vfs + r'''
static void reset(void) {
 memset(&root_mount,0,sizeof(root_mount));strcpy(root_mount.fs.f_fstypename,"hfs");
 memset(&root,0,sizeof(root));memset(&parent,0,sizeof(parent));memset(&marker,0,sizeof(marker));memset(&bag,0,sizeof(bag));
 root.type=parent.type=bag.type=VDIR;marker.type=VREG;
 parent.attr.va_mode=0755;parent.attr.va_nlink=2;parent.attr.va_supported=511;parent.attr.va_fileid=1;
 bag.attr=parent.attr;bag.attr.va_fileid=3;
 marker.attr.va_mode=0100400;marker.attr.va_nlink=1;marker.attr.va_supported=511;marker.attr.va_fileid=2;
 marker.attr.va_data_size=sizeof(IOS6LEO_PLAIN_MARKER_CONTENT)-1;
 strcpy(markerData,IOS6LEO_PLAIN_MARKER_CONTENT);
 extendedSecurity=1;cow=1;rootvnode=&root;lookupError=readError=shortRead=dirError=hasBag=0;dirEof=1;bagsAbsent=1;badLookup=0;markerReads=createDuringProof=0;
}
static void expect(int want){assert(plain_provisioned(0)==want);assert(!contexts && !uioLive && !aclLive);assert(!root.refs && !parent.refs && !marker.refs && !bag.refs);}
int main(void){
 reset();struct vnode_attr poisoned;memset(&poisoned,0xAB,sizeof(poisoned));parent.error=EACCES;
 assert(!plain_getattr(&parent,&poisoned,9));assert(!poisoned.va_acl);
 reset();extendedSecurity=0;parent.attr.va_supported=31;marker.attr.va_supported=31;expect(1);
 reset();expect(1);
 reset();bagsAbsent=0;expect(1);
 reset();bagsAbsent=0;bag.attr.va_uid=501;expect(0);
 reset();bagsAbsent=0;bag.attr.va_mode=0777;expect(0);
 reset();bagsAbsent=0;bag.acl=1;expect(0);
 reset();cow=0;expect(0);
 reset();rootvnode=0;expect(0);
 reset();strcpy(root_mount.fs.f_fstypename,"apfs");expect(0);
 reset();root_mount.flags=MNT_CPROTECT;expect(0);
 reset();root_mount.flags=MNT_IGNORE_OWNERSHIP;expect(0);
 reset();parent.attr.va_uid=501;expect(0);
 reset();parent.attr.va_mode=0775;expect(0);
 reset();parent.attr.va_mode=01775;expect(0);
 reset();parent.type=VLNK;expect(0);
 reset();parent.acl=1;expect(0);
 reset();parent.error=EACCES;expect(0);
 reset();parent.attr.va_supported=31;expect(0);
 reset();badLookup=IOS6LEO_PLAIN_MARKER_PATH;lookupError=ENOENT;expect(0);
 reset();marker.type=VLNK;expect(0);
 reset();marker.attr.va_mode=0100600;expect(0);
 reset();marker.attr.va_uid=501;expect(0);
 reset();marker.attr.va_nlink=2;expect(0);
 reset();marker.acl=1;expect(0);
 reset();markerData[0]='X';expect(0);
 reset();marker.attr.va_data_size++;expect(0);
 reset();readError=EACCES;expect(0);
 reset();shortRead=1;expect(0);
 reset();badLookup="/private/var/keybags";lookupError=EACCES;expect(0);
 reset();bagsAbsent=0;bag.type=VREG;expect(0);
 reset();bagsAbsent=0;bag.type=VLNK;expect(0);
 reset();bagsAbsent=0;hasBag=1;expect(0);
 reset();bagsAbsent=0;dirError=EACCES;expect(0);
 reset();bagsAbsent=0;dirEof=0;expect(0);
 reset();expect(1);bagsAbsent=0;hasBag=1;expect(0);
 reset();createDuringProof=1;expect(0);
 return 0;
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            src, exe = Path(tmp) / 'vfs.cpp', Path(tmp) / 'vfs'
            src.write_text(harness)
            subprocess.run(['c++', '-std=c++98', '-Wall', '-Wextra', '-Werror', '-Wno-misleading-indentation', '-I', str(ARM), str(src), '-o', str(exe)], check=True)
            subprocess.run([str(exe)], check=True)

    def test_fresh_fixture_policy_and_revalidation(self):
        source = ARM / 'IOS6LeoPlainKeyState.cpp'
        self.assertTrue(source.exists(), 'fresh plaintext state backend is not implemented')
        text = source.read_text()
        policy = text.split('// HD2_PLAIN_KEY_POLICY_BEGIN\n', 1)[1].split('// HD2_PLAIN_KEY_POLICY_END', 1)[0]
        harness = r'''
#include <assert.h>
#include <stdint.h>
#include <stddef.h>
#include <string.h>
#include "IOS6LeoPlainKeyState.h"
''' + policy + r'''
static int fresh = 1, checks;
static int provision(void *) { ++checks; return fresh; }
static void entry(unsigned char *p, const char *name) {
    memset(p,0,32); p[0]=1; p[16]=32; p[18]=(unsigned char)strlen(name);
    p[20]=4; memcpy(p+21,name,strlen(name)+1);
}
int main(void) {
    const char marker[] = "HD2Port PlaintextNoPasscode v1\nFresh fixture; no configured passcode or keybags.\nNo Apple encryption or authentication is implemented.\n";
    assert(ios6leo_plain_marker_valid(marker,sizeof(marker)-1,0,0,0400,1));
    assert(!ios6leo_plain_marker_valid(marker,sizeof(marker)-2,0,0,0400,1));
    assert(!ios6leo_plain_marker_valid(marker,sizeof(marker),0,0,0400,1));
    char changed[sizeof(marker)]; memcpy(changed,marker,sizeof(marker)); changed[5]='X';
    assert(!ios6leo_plain_marker_valid(changed,sizeof(marker)-1,0,0,0400,1));
    assert(!ios6leo_plain_marker_valid(marker,sizeof(marker)-1,501,0,0400,1));
    assert(!ios6leo_plain_marker_valid(marker,sizeof(marker)-1,0,501,0400,1));
    assert(!ios6leo_plain_marker_valid(marker,sizeof(marker)-1,0,0,0600,1));
    assert(!ios6leo_plain_marker_valid(marker,sizeof(marker)-1,0,0,0440,1));
    assert(!ios6leo_plain_marker_valid(marker,sizeof(marker)-1,0,0,0400,2));
    unsigned char dirs[64]; entry(dirs,"."); entry(dirs+32,"..");
    assert(ios6leo_plain_directory_empty(dirs,64,1,2));
    assert(ios6leo_plain_directory_empty(dirs,0,1,0));
    assert(!ios6leo_plain_directory_empty(dirs,64,0,2));
    assert(!ios6leo_plain_directory_empty(dirs,64,1,1));
    entry(dirs+32,"x.kb"); assert(!ios6leo_plain_directory_empty(dirs,64,1,2));
    entry(dirs+32,".."); dirs[16]=0; assert(!ios6leo_plain_directory_empty(dirs,64,1,2));
    entry(dirs,"."); dirs[18]=40; assert(!ios6leo_plain_directory_empty(dirs,64,1,2));
    entry(dirs,"."); dirs[22]='X'; assert(!ios6leo_plain_directory_empty(dirs,64,1,2));
    entry(dirs,"."); assert(!ios6leo_plain_directory_empty(dirs,63,1,2));
    uint64_t out=99; int initialized=0;
    IOS6LeoPlainKeyCall call; memset(&call,0,sizeof(call));
    call.scalarOutputCount=1; call.scalarOutput=&out;
    assert(ios6leo_plain_dispatch(17,&call,&initialized,provision,0)!=0); assert(out==99);
    memset(&call,0,sizeof(call));
    assert(ios6leo_plain_dispatch(0,&call,&initialized,provision,0)==0); assert(initialized);
    call.scalarOutputCount=1; call.scalarOutput=&out;
    int before=checks;
    assert(ios6leo_plain_dispatch(17,&call,&initialized,provision,0)==0); assert(out==3 && checks==before+1);
    fresh=0; out=99;
    assert(ios6leo_plain_dispatch(17,&call,&initialized,provision,0)!=0); assert(out==99);
    fresh=1; out=99;
    for (unsigned selector=1;selector<64;++selector) if(selector!=17) {
        assert(ios6leo_plain_dispatch(selector,&call,&initialized,provision,0)!=0); assert(out==99);
    }
    assert(ios6leo_plain_dispatch(17,0,&initialized,provision,0)!=0);
    call.scalarInputCount=1; assert(ios6leo_plain_dispatch(17,&call,&initialized,provision,0)!=0); call.scalarInputCount=0;
    call.structureInputSize=1; assert(ios6leo_plain_dispatch(17,&call,&initialized,provision,0)!=0); call.structureInputSize=0;
    call.structureOutputSize=1; assert(ios6leo_plain_dispatch(17,&call,&initialized,provision,0)!=0); call.structureOutputSize=0;
    call.hasInputDescriptor=1; assert(ios6leo_plain_dispatch(17,&call,&initialized,provision,0)!=0); call.hasInputDescriptor=0;
    call.hasOutputDescriptor=1; assert(ios6leo_plain_dispatch(17,&call,&initialized,provision,0)!=0); call.hasOutputDescriptor=0;
    call.scalarOutputCount=2; assert(ios6leo_plain_dispatch(17,&call,&initialized,provision,0)!=0); call.scalarOutputCount=1;
    call.scalarOutput=0; assert(ios6leo_plain_dispatch(17,&call,&initialized,provision,0)!=0); call.scalarOutput=&out;
    assert(ios6leo_plain_dispatch(0,&call,&initialized,provision,0)!=0);
    fresh=0; initialized=0; memset(&call,0,sizeof(call));
    assert(ios6leo_plain_dispatch(0,&call,&initialized,provision,0)!=0); assert(!initialized);
    return 0;
}
'''
        with tempfile.TemporaryDirectory() as tmp:
            src, exe = Path(tmp) / 'policy.cpp', Path(tmp) / 'policy'
            src.write_text(harness)
            subprocess.run(['c++', '-std=c++98', '-Wall', '-Wextra', '-Werror', '-I', str(ARM), str(src), '-o', str(exe)], check=True)
            subprocess.run([str(exe)], check=True)


if __name__ == '__main__':
    unittest.main()
