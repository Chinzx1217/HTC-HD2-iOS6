#ifndef LEO_WIFI_DHCP_RUNTIME_ABI_H
#define LEO_WIFI_DHCP_RUNTIME_ABI_H
#include "cf_abi.h"
typedef unsigned long leo_size;
typedef void LeoFILE;
typedef void (*LeoSignalHandler)(int);
typedef struct {leo_u32 numer,denom;} LeoTimebase;
extern CFMutableDictionaryRef IOServiceMatching(const char *);
extern leo_u32 IOServiceGetMatchingService(leo_u32,CFDictionaryRef);
extern CFTypeRef IORegistryEntryCreateCFProperty(leo_u32,CFStringRef,CFAllocatorRef,leo_u32);
extern int IOObjectRelease(leo_u32);
extern int posix_spawn(int *,const char *,const void *,const void *,char *const [],char *const []);
extern int waitpid(int,int *,int);
extern int kill(int,int);
extern unsigned sleep(unsigned);
extern LeoSignalHandler signal(int,LeoSignalHandler);
extern void syslog(int,const char *,...);
extern int *__error(void);
extern leo_u64 mach_absolute_time(void);
extern int mach_timebase_info(LeoTimebase *);
extern LeoFILE *fopen(const char *,const char *);
extern leo_size fread(void *,leo_size,leo_size,LeoFILE *);
extern int ferror(LeoFILE *);
extern int fclose(LeoFILE *);
extern unsigned char *CC_SHA256(const void *,leo_u32,unsigned char *);
extern void *memcpy(void *,const void *,leo_size);
extern void *memset(void *,int,leo_size);
#endif
