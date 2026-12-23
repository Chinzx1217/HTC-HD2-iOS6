#include "cf_abi.h"
extern CFMutableDictionaryRef IOServiceMatching(const char *);
extern leo_u32 IOServiceGetMatchingService(leo_u32,CFDictionaryRef);
extern CFTypeRef IORegistryEntryCreateCFProperty(leo_u32,CFStringRef,CFAllocatorRef,leo_u32);
extern int IOObjectRelease(leo_u32);
extern int strcmp(const char *,const char *);
extern int snprintf(char *,unsigned long,const char *,...);
/* Darwin armv7 public socket/ifaddrs ABI, len precedes family. */
struct LeoSockaddr {unsigned char length,family;char data[14];};
struct LeoIfaddrs {struct LeoIfaddrs *next;char *name;unsigned flags;struct LeoSockaddr *address,*mask,*destination;void *data;};
extern int getifaddrs(struct LeoIfaddrs **);
extern void freeifaddrs(struct LeoIfaddrs *);
