#if BOARD_CONFIG_QSD8250_LEO
#include "IOS6LeoPlainKeyState.h"
#include <IOKit/IOService.h>
#include <IOKit/IOUserClient.h>
#include <IOKit/IOLib.h>
extern "C" {
#include <sys/types.h>
#include <sys/time.h>
#include <sys/vnode.h>
#include <sys/vnode_if.h>
#include <sys/mount.h>
#include <sys/kauth.h>
#include <sys/uio.h>
#include <sys/dirent.h>
#include <sys/errno.h>
extern vfs_context_t vfs_context_kernel(void);
extern vnode_t rootvnode;
extern dev_t rootdev;
extern int ios7leo_cow_root_writable(unsigned, unsigned);
}

// HD2_PLAIN_KEY_POLICY_BEGIN
int ios6leo_plain_marker_valid(const void *bytes, size_t length,
 unsigned uid, unsigned gid, unsigned mode, unsigned links)
{
 static const char expected[] = IOS6LEO_PLAIN_MARKER_CONTENT;
 return bytes && uid == 0 && gid == 0 && mode == 0400 && links == 1 &&
        length == sizeof(expected)-1 && !memcmp(bytes, expected, length);
}

int ios6leo_plain_directory_empty(const void *bytes, size_t length,
 int eof, int entries)
{
 /* VNODE_READDIR_EXTENDED wire layout: ino64, seekoff64, reclen16,
  * namlen16, type8, NUL-terminated name. Avoid unaligned structure loads.
  */
 const unsigned char *p = (const unsigned char *)bytes;
 size_t at = 0;
 int seen = 0;
 if (!eof || entries < 0 || (length && !p)) return 0;
 while (at < length) {
  if (length-at < 22) return 0;
  unsigned reclen = p[at+16] | (unsigned)p[at+17]<<8;
  unsigned namlen = p[at+18] | (unsigned)p[at+19]<<8;
  if (reclen < 22 || reclen > length-at || reclen % 4 ||
      namlen > reclen-22 || p[at+21+namlen] != 0) return 0;
  if (!((namlen == 1 && p[at+21] == '.') ||
        (namlen == 2 && p[at+21] == '.' && p[at+22] == '.'))) return 0;
  at += reclen;
  if (++seen > 2) return 0;
 }
 return seen == entries;
}

int ios6leo_plain_dispatch(unsigned selector, const IOS6LeoPlainKeyCall *call,
 int *initialized, IOS6LeoPlainProvisionCheck check, void *context)
{
 if (!call || !initialized || !check) return IOS6LeoPlainBadArgument;
 if (selector != 0 && selector != 17) return IOS6LeoPlainUnsupported;
 if (call->scalarInputCount || call->structureInputSize ||
     call->structureOutputSize || call->hasInputDescriptor ||
     call->hasOutputDescriptor) return IOS6LeoPlainBadArgument;
 if (selector == 0 ? call->scalarOutputCount != 0 :
     (call->scalarOutputCount != 1 || !call->scalarOutput))
  return IOS6LeoPlainBadArgument;
 if (selector == 17 && !*initialized) return IOS6LeoPlainNotReady;
 if (!check(context)) {
  *initialized = 0;
  return IOS6LeoPlainNotReady;
 }
 if (selector == 0) *initialized = 1;
 else call->scalarOutput[0] = 3; /* Stock MC: no configured passcode. */
 return IOS6LeoPlainOK;
}
// HD2_PLAIN_KEY_POLICY_END

/* Only reads. No keybag creation, deletion, passcode verification, key
 * generation, encryption, decryption, or authentication is implemented.
 * This deliberately refuses an ordinary/unknown root without provisioning.
 */
static int plain_getattr(vnode_t vp, struct vnode_attr *va, vfs_context_t ctx)
{
 /* VATTR_INIT only initializes masks in XNU, not output fields. */
 memset(va, 0, sizeof(*va));
 VATTR_INIT(va);
 VATTR_WANTED(va, va_uid); VATTR_WANTED(va, va_gid);
 VATTR_WANTED(va, va_mode); VATTR_WANTED(va, va_nlink);
 VATTR_WANTED(va, va_data_size); VATTR_WANTED(va, va_acl);
 int error = vnode_getattr(vp, va, ctx);
 int aclSupported = VATTR_IS_SUPPORTED(va, va_acl);
 int aclFree = aclSupported ?
  (!va->va_acl || va->va_acl->acl_entrycount == KAUTH_FILESEC_NOACL) :
  (!va->va_acl && !vfs_extendedsecurity(vnode_mount(vp)));
 /* vnode_getattr clears the ACL request on mounts without extended
  * security. In that case POSIX ownership/mode are the actual controls. */
 if (aclSupported && va->va_acl) { kauth_acl_free(va->va_acl); va->va_acl = 0; }
 return !error && aclFree && VATTR_IS_SUPPORTED(va, va_uid) &&
        VATTR_IS_SUPPORTED(va, va_gid) && VATTR_IS_SUPPORTED(va, va_mode) &&
        VATTR_IS_SUPPORTED(va, va_nlink) && VATTR_IS_SUPPORTED(va, va_data_size);
}

static int plain_trusted_parent(const char *path, mount_t rootMount,
 vfs_context_t ctx)
{
 vnode_t vp = 0;
 if (vnode_lookup(path, VNODE_LOOKUP_NOFOLLOW | VNODE_LOOKUP_NOCROSSMOUNT,
                  &vp, ctx)) return 0;
 struct vnode_attr va;
 int trusted = vnode_mount(vp) == rootMount && vnode_vtype(vp) == VDIR &&
               plain_getattr(vp, &va, ctx) && va.va_uid == 0 &&
               !(va.va_mode & 0022);
 vnode_put(vp);
 return trusted;
}

static int plain_marker(mount_t rootMount, vfs_context_t ctx)
{
 vnode_t vp = 0;
 if (vnode_lookup(IOS6LEO_PLAIN_MARKER_PATH,
     VNODE_LOOKUP_NOFOLLOW | VNODE_LOOKUP_NOCROSSMOUNT, &vp, ctx)) return 0;
 char bytes[sizeof(IOS6LEO_PLAIN_MARKER_CONTENT)];
 struct vnode_attr before, after;
 int resid = -1;
 int valid = vnode_mount(vp) == rootMount && vnode_vtype(vp) == VREG &&
             plain_getattr(vp, &before, ctx) &&
             before.va_data_size == sizeof(bytes)-1;
 if (valid) {
  int error = vn_rdwr(UIO_READ, vp, bytes, sizeof(bytes), 0, UIO_SYSSPACE,
                     0, vfs_context_ucred(ctx), &resid,
                     vfs_context_proc(ctx));
  valid = !error && resid == 1 && plain_getattr(vp, &after, ctx) &&
          before.va_data_size == after.va_data_size &&
          ios6leo_plain_marker_valid(bytes, sizeof(bytes)-1, after.va_uid,
                                    after.va_gid, after.va_mode & 07777, after.va_nlink) &&
          ios6leo_plain_marker_valid(bytes, sizeof(bytes)-1, before.va_uid,
                                    before.va_gid, before.va_mode & 07777, before.va_nlink);
 }
 vnode_put(vp);
 return valid;
}

static int plain_empty_bag_directory(const char *path, mount_t rootMount,
 vfs_context_t ctx)
{
 vnode_t vp = 0;
 int error = vnode_lookup(path, VNODE_LOOKUP_NOFOLLOW | VNODE_LOOKUP_NOCROSSMOUNT,
                          &vp, ctx);
 if (error == ENOENT) return 1;
 if (error) return 0;
 struct vnode_attr before, after;
 int valid = vnode_mount(vp) == rootMount && vnode_vtype(vp) == VDIR &&
             plain_getattr(vp, &before, ctx) && before.va_uid == 0 &&
             !(before.va_mode & 0022);
 if (valid) {
  unsigned char bytes[512];
  uio_t uio = uio_create(1, 0, UIO_SYSSPACE, UIO_READ);
  if (!uio) valid = 0;
  else {
   int eof = 0, entries = 0;
   error = uio_addiov(uio, (user_addr_t)(uintptr_t)bytes, sizeof(bytes));
   if (!error) error = VNOP_READDIR(vp, uio, VNODE_READDIR_EXTENDED,
                                  &eof, &entries, ctx);
   user_ssize_t resid = uio_resid(uio);
   valid = !error && resid >= 0 && resid <= (user_ssize_t)sizeof(bytes) &&
           ios6leo_plain_directory_empty(bytes, sizeof(bytes)-resid, eof, entries) &&
           plain_getattr(vp, &after, ctx) && after.va_uid == 0 &&
           !(after.va_mode & 0022);
   uio_free(uio);
  }
 }
 vnode_put(vp);
 return valid;
}

static int plain_provisioned(void *)
{
 /* vfs_rootvnode() requires a mounted root; do not call it during PE start. */
 if (!rootvnode || !ios7leo_cow_root_writable(major(rootdev), minor(rootdev))) return 0;
 vnode_t root = vfs_rootvnode();
 if (!root) return 0;
 mount_t mp = vnode_mount(root);
 struct vfsstatfs *fs = mp ? vfs_statfs(mp) : 0;
 int valid = fs && !strcmp(fs->f_fstypename, "hfs") &&
             !(vfs_flags(mp) & (MNT_CPROTECT | MNT_IGNORE_OWNERSHIP));
 vfs_context_t ctx = valid ? vfs_context_create(vfs_context_kernel()) : 0;
 if (!ctx) valid = 0;
 static const char *parents[] = {
  "/", "/System", "/System/Library", "/System/Library/HD2Port",
  "/private", "/private/var"
 };
 for (unsigned i = 0; valid && i < sizeof(parents)/sizeof(parents[0]); ++i)
  valid = plain_trusted_parent(parents[i], mp, ctx);
 if (valid) valid = plain_marker(mp, ctx);
 /* Stock MobileKeyBag constructs /private/var/keybags/systembag.kb and
  * arbitrary names within that directory. Enumerate all entries, not a
  * whitelist of filenames. Both spellings fail closed on case-sensitive HFS.
  */
 if (valid) valid = plain_empty_bag_directory("/private/var/keybags", mp, ctx);
 if (valid) valid = plain_empty_bag_directory("/private/var/Keybags", mp, ctx);
 if (valid) valid = plain_marker(mp, ctx);
 /* Recheck both directories after the second marker read; provisioning
  * must not become nonempty while its evidence is being collected. */
 if (valid) valid = plain_empty_bag_directory("/private/var/keybags", mp, ctx);
 if (valid) valid = plain_empty_bag_directory("/private/var/Keybags", mp, ctx);
 if (ctx) vfs_context_rele(ctx);
 vnode_put(root);
 return valid;
}

class IOS6LeoPlainKeyState : public IOService {
 OSDeclareDefaultStructors(IOS6LeoPlainKeyState)
public:
 virtual bool start(IOService *provider);
 virtual IOReturn newUserClient(task_t, void *, UInt32, OSDictionary *, IOUserClient **);
};
class IOS6LeoPlainKeyStateClient : public IOUserClient {
 OSDeclareDefaultStructors(IOS6LeoPlainKeyStateClient)
 IOLock *gate;
 int initialized;
 unsigned queryNotes;
 bool closed;
public:
 virtual bool initWithTask(task_t, void *, UInt32, OSDictionary *);
 virtual void free();
 virtual IOReturn clientClose();
 virtual IOReturn externalMethod(uint32_t, IOExternalMethodArguments *,
                                 IOExternalMethodDispatch *, OSObject *, void *);
};
OSDefineMetaClassAndStructors(IOS6LeoPlainKeyState, IOService)
OSDefineMetaClassAndStructors(IOS6LeoPlainKeyStateClient, IOUserClient)

bool IOS6LeoPlainKeyState::start(IOService *provider)
{
 if (!IOService::start(provider)) return false;
 setName("AppleKeyStore"); /* Stock path compatibility, not a crypto claim. */
 setProperty("HD2PortBackend", "fresh-plaintext-metadata-only");
 setProperty("AppleCryptographyImplemented", false);
 setProperty("AuthenticationImplemented", false);
 setProperty("PasscodeOperationsSupported", false);
 setProperty("HD2ProvisioningMarkerPath", IOS6LEO_PLAIN_MARKER_PATH);
 /* MKB opens this exact IOResources path, without driver matching. Keep
  * the metadata endpoint out of automatic hardware-personality matching. */
 return true;
}

bool IOS6LeoPlainKeyStateClient::initWithTask(task_t task, void *security,
 UInt32 type, OSDictionary *properties)
{
 gate = 0; initialized = 0; queryNotes = 0; closed = false;
 if (type != 0 || !IOUserClient::initWithTask(task, security, type, properties)) return false;
 gate = IOLockAlloc();
 return gate != 0;
}
void IOS6LeoPlainKeyStateClient::free()
{
 if (gate) IOLockFree(gate);
 IOUserClient::free();
}
IOReturn IOS6LeoPlainKeyStateClient::clientClose()
{
 IOLockLock(gate); closed = true; initialized = 0; IOLockUnlock(gate);
 terminate();
 return kIOReturnSuccess;
}
IOReturn IOS6LeoPlainKeyStateClient::externalMethod(uint32_t selector,
 IOExternalMethodArguments *args, IOExternalMethodDispatch *, OSObject *, void *)
{
 if (!args) return kIOReturnBadArgument;
 IOS6LeoPlainKeyCall call;
 call.scalarInputCount = args->scalarInputCount;
 call.scalarOutputCount = args->scalarOutputCount;
 call.structureInputSize = args->structureInputSize;
 call.structureOutputSize = args->structureOutputSize;
 call.hasInputDescriptor = args->structureInputDescriptor != 0;
 call.hasOutputDescriptor = args->structureOutputDescriptor != 0;
 call.scalarOutput = args->scalarOutput;
 IOLockLock(gate);
 int result = closed ? IOS6LeoPlainNotReady :
  ios6leo_plain_dispatch(selector, &call, &initialized, plain_provisioned, 0);
 if (queryNotes<8U) { ++queryNotes; IOLog("HD2 plaintext metadata selector=%u policy-result=%d initialized=%u\n",selector,result,(unsigned)initialized); }
 IOLockUnlock(gate);
 switch (result) {
 case IOS6LeoPlainOK: return kIOReturnSuccess;
 case IOS6LeoPlainBadArgument: return kIOReturnBadArgument;
 case IOS6LeoPlainUnsupported: return kIOReturnUnsupported;
 default: return kIOReturnNotReady;
 }
}
IOReturn IOS6LeoPlainKeyState::newUserClient(task_t task, void *security,
 UInt32 type, OSDictionary *properties, IOUserClient **handler)
{
 if (!handler) return kIOReturnBadArgument;
 *handler = 0;
 if (type != 0) return kIOReturnUnsupported;
 IOS6LeoPlainKeyStateClient *client = new IOS6LeoPlainKeyStateClient;
 if (!client) return kIOReturnNoMemory;
 if (!client->initWithTask(task, security, type, properties)) {
  client->release(); return kIOReturnNoMemory;
 }
 if (!client->attach(this)) { client->release(); return kIOReturnError; }
 if (!client->start(this)) { client->detach(this); client->release(); return kIOReturnError; }
 *handler = client;
 return kIOReturnSuccess;
}
static void plain_tree_note(const char *stage)
{
 const IORegistryPlane *plane=IORegistryEntry::getPlane("IODeviceTree");
 OSIterator *iterator=IORegistryEntry::getRegistryRoot()->getChildIterator(plane);
 if(iterator){
  IORegistryEntry *node;unsigned n=0;
  while(n<4 && (node=(IORegistryEntry *)iterator->getNextObject())){
   IOLog("HD2 DT %s child=%u class=%s name=%s compatible=%u model=%u\n",
    stage,n++,node->getMetaClass()->getClassName(),node->getName(plane),
    node->getProperty("compatible")?1U:0U,node->getProperty("model")?1U:0U);
  }
  iterator->release();
 }
}
extern "C" int ios6leo_publish_plain_key_state(void)
{
 plain_tree_note("before");
 IORegistryEntry *existing = IORegistryEntry::fromPath("IOService:/IOResources/AppleKeyStore");
 if (existing) { existing->release(); return 0; }
 IOService *resources = IOService::getResourceService();
 if (!resources) return 0;
 IOS6LeoPlainKeyState *service = new IOS6LeoPlainKeyState;
 if (!service) return 0;
 if (!service->init() || !service->attach(resources)) { service->release(); return 0; }
 if (!service->start(resources)) { service->detach(resources); service->release(); return 0; }
 service->release();
 plain_tree_note("after");
 IOLog("HD2 fresh plaintext key-state metadata service: no Apple crypto or authentication\n");
 return 1;
}
#endif
