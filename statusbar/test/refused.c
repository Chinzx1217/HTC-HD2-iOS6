/* Emulator test only, never for the phone. In place of leo-airplane at /sbin/mount_nfs: starts itself once more, which becomes user
 * mobile and tries to save the airplane switch WITHOUT having the permission; the first one becomes the real leo-airplane.
 * The kernel log shows the result: PROC exit ... status=10: refused with the access error, as it must be; 77: allowed, bad;
 * 20: another error; 30..33: not tested. */
#include "runtime_abi.h"
extern int setuid(unsigned), setgid(unsigned), getuid(void), getppid(void), execv(const char *, char *const []);
extern CFTypeRef SCPreferencesCreateWithAuthorization(CFAllocatorRef, CFStringRef, CFStringRef, const void *);
extern unsigned char SCPreferencesLock(CFTypeRef, unsigned char);
extern int SCError(void);

int main(void)
{
	static char self[] = "/sbin/mount_nfs", real[] = "/usr/local/libexec/leo-airplane";
	static char *again[] = { self, 0 }, *next[] = { real, 0 }, *none[] = { 0 };
	int pid = 0;
	if (getppid() == 1) {                                       /* started by launchd */
		(void)posix_spawn(&pid, self, 0, 0, again, none);
		(void)execv(real, next);
		return 30;
	}
	(void)sleep(30);
	if (setgid(501) || setuid(501) || getuid() != 501) return 31;
	CFTypeRef p = SCPreferencesCreateWithAuthorization(0, CFStringCreateWithCString(0, "refused", LEO_CF_ASCII),
	                                                   CFStringCreateWithCString(0, "com.apple.radios.plist", LEO_CF_ASCII), 0);
	if (!p) return 32;
	if (SCPreferencesLock(p, 1)) return 77;
	return SCError() == 1003 ? 10 : 20;
}
