#ifndef LEO_WIFI_DHCP_CF_ABI_H
#define LEO_WIFI_DHCP_CF_ABI_H
/* C ABI declarations verified against the original armv7 cache exports.
 * No SDK-private structure layouts or Objective-C runtime are used. */
typedef unsigned char leo_bool;
typedef unsigned int leo_u32;
typedef unsigned long long leo_u64;
typedef signed long long leo_i64;
typedef signed long CFIndex;
typedef unsigned long CFTypeID;
typedef const void *CFTypeRef;
typedef const void *CFAllocatorRef;
typedef const void *CFStringRef;
typedef const void *CFDictionaryRef;
typedef void *CFMutableDictionaryRef;
typedef const void *CFNumberRef;
typedef const void *CFBooleanRef;
extern CFTypeID CFGetTypeID(CFTypeRef);
extern CFTypeID CFDictionaryGetTypeID(void);
extern CFTypeID CFStringGetTypeID(void);
extern CFTypeID CFBooleanGetTypeID(void);
extern CFTypeID CFNumberGetTypeID(void);
extern const void *CFDictionaryGetValue(CFDictionaryRef,const void *);
extern leo_bool CFBooleanGetValue(CFBooleanRef);
extern leo_bool CFNumberIsFloatType(CFNumberRef);
extern leo_bool CFNumberGetValue(CFNumberRef,int,void *);
extern CFStringRef CFStringCreateWithCString(CFAllocatorRef,const char *,leo_u32);
extern CFIndex CFStringGetLength(CFStringRef);
extern leo_bool CFStringGetCString(CFStringRef,char *,CFIndex,leo_u32);
extern void CFRelease(CFTypeRef);
#define LEO_CF_ASCII 0x0600U
#define LEO_CF_SINT64 4
#endif
