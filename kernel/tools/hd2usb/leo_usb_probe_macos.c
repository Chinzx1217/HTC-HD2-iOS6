/*
 * Native macOS read-only USB transport probe for the HTC HD2 bootloader (HSPL).
 * Same phases as leo_usb_probe.py, but through IOKit directly (no VM in the
 * path), to tell a Parallels/virtual-EHCI problem apart from SPL behaviour.
 *
 *   P0  open device; if unconfigured (macOS loads no driver for 0bb4:00ce)
 *       select configuration 1 (standard SET_CONFIGURATION, as every host
 *       does on enumeration); list pipes with direction/type/maxPacket
 *   P1  passive listen on bulk IN (2 s)
 *   P2  SET_CONTROL_LINE_STATE(DTR=1), same class request as Linux ipaq
 *   P3  passive listen (1 s)
 *   P4  ONE bulk OUT of a single carriage return, 1 s timeout
 *   P5  passive listen (2 s)
 *
 * The only OUT payload is "\r" (send_allowed() refuses anything else).
 * Build: clang -Wall -O2 -o leo_usb_probe_macos leo_usb_probe_macos.c \
 *          -framework IOKit -framework CoreFoundation
 * The phone must be connected to the Mac (not to a VM) on the tricolour
 * screen showing "USB".
 */
#include <stdio.h>
#include <pthread.h>
#include <unistd.h>
#include <string.h>
#include <CoreFoundation/CoreFoundation.h>
#include <IOKit/IOKitLib.h>
#include <IOKit/IOCFPlugIn.h>
#include <IOKit/usb/IOUSBLib.h>

#define VID 0x0BB4
#define PID 0x00CE

typedef IOUSBDeviceInterface320 **Dev;
typedef IOUSBInterfaceInterface300 **Intf;

static const char *kr_name(IOReturn kr)
{
	switch (kr) {
	case kIOReturnSuccess: return "OK";
	case kIOUSBTransactionTimeout: return "TIMEOUT (device did not complete: NAK)";
	case kIOUSBPipeStalled: return "PIPE STALLED";
	case kIOReturnNoDevice: return "NO DEVICE";
	case kIOReturnExclusiveAccess: return "EXCLUSIVE ACCESS (another owner, e.g. a VM)";
	case kIOReturnNotResponding: return "NOT RESPONDING";
	case kIOReturnAborted: return "ABORTED";
	default: return "other";
	}
}

/* Watchdog: macOS may ignore ReadPipeTO/WritePipeTO timeouts; cancel the
 * pending transfer on this one pipe with AbortPipe after `ms`. */
struct wd { Intf intf; UInt8 pipe; int ms; volatile int done; volatile int fired; };
static void *wd_run(void *a)
{
	struct wd *w = a;
	for (int t = 0; t < w->ms && !w->done; t += 10)
		usleep(10000);
	if (!w->done) { w->fired = 1; (*w->intf)->AbortPipe(w->intf, w->pipe); }
	return NULL;
}
static pthread_t wd_start(struct wd *w)
{
	pthread_t th;
	w->done = 0; w->fired = 0;
	pthread_create(&th, NULL, wd_run, w);
	return th;
}
static void wd_stop(struct wd *w, pthread_t th)
{
	w->done = 1;
	pthread_join(th, NULL);
}

static void listen_in(Intf intf, UInt8 pipe, int ms, const char *label)
{
	UInt8 buf[512];
	unsigned total = 0;
	int waited = 0;
	printf("%s:", label);
	while (waited < ms) {
		UInt32 n = sizeof(buf);
		struct wd w = { intf, pipe, 300, 0, 0 };
		pthread_t th = wd_start(&w);
		IOReturn kr = (*intf)->ReadPipeTO(intf, pipe, buf, &n, 250, 250);
		wd_stop(&w, th);
		waited += 300;
		if (w.fired && kr == kIOReturnAborted) {
			(*intf)->ClearPipeStallBothEnds(intf, pipe);
			continue;
		}
		if (kr == kIOUSBTransactionTimeout) {
			(*intf)->ClearPipeStallBothEnds(intf, pipe);
			continue;
		}
		if (kr != kIOReturnSuccess) {
			printf(" stopped with 0x%08x %s", kr, kr_name(kr));
			break;
		}
		if (n) {
			printf("\n    %u bytes:", (unsigned)n);
			for (UInt32 i = 0; i < n && i < 128; i++)
				printf(" %02x", buf[i]);
			printf("\n    ascii: ");
			for (UInt32 i = 0; i < n && i < 128; i++)
				putchar(buf[i] >= 32 && buf[i] < 127 ? buf[i] : '.');
			total += n;
		}
	}
	printf("\n    received %u bytes\n", total);
}

static IOReturn send_allowed(Intf intf, UInt8 pipe, const char *data)
{
	if (strcmp(data, "\r") != 0) {
		fprintf(stderr, "refusing to send: not in the read-only allow-list\n");
		return kIOReturnNotPermitted;
	}
	struct wd w = { intf, pipe, 1500, 0, 0 };
	pthread_t th = wd_start(&w);
	IOReturn kr = (*intf)->WritePipeTO(intf, pipe, (void *)data, 1, 1000, 1000);
	wd_stop(&w, th);
	if (w.fired)
		printf("P4 (watchdog aborted the OUT transfer after 1.5 s: device never accepted it)\n");
	return kr;
}

int main(void)
{
	setvbuf(stdout, NULL, _IONBF, 0);
	printf("P0 start\n");
	CFMutableDictionaryRef match = IOServiceMatching(kIOUSBDeviceClassName);
	SInt32 vid = VID, pid = PID;
	CFDictionarySetValue(match, CFSTR(kUSBVendorID), CFNumberCreate(NULL, kCFNumberSInt32Type, &vid));
	CFDictionarySetValue(match, CFSTR(kUSBProductID), CFNumberCreate(NULL, kCFNumberSInt32Type, &pid));
	io_service_t svc = IOServiceGetMatchingService(kIOMainPortDefault, match);
	if (!svc) { printf("P0 device 0bb4:00ce not found on the Mac (still attached to a VM?)\n"); return 1; }

	IOCFPlugInInterface **plug = NULL; SInt32 score;
	IOReturn kr = IOCreatePlugInInterfaceForService(svc, kIOUSBDeviceUserClientTypeID, kIOCFPlugInInterfaceID, &plug, &score);
	IOObjectRelease(svc);
	if (kr || !plug) { printf("P0 plugin: 0x%08x\n", kr); return 1; }
	Dev dev = NULL;
	(*plug)->QueryInterface(plug, CFUUIDGetUUIDBytes(kIOUSBDeviceInterfaceID320), (LPVOID *)&dev);
	(*plug)->Release(plug);
	if (!dev) { printf("P0 no device interface\n"); return 1; }

	kr = (*dev)->USBDeviceOpen(dev);
	printf("P0 USBDeviceOpen: 0x%08x %s\n", kr, kr_name(kr));
	if (kr) { (*dev)->Release(dev); return 1; }
	UInt8 speed = 0, cfg = 0;
	(*dev)->GetDeviceSpeed(dev, &speed);
	(*dev)->GetConfiguration(dev, &cfg);
	printf("P0 speed %s, current configuration %u\n",
	       speed == kUSBDeviceSpeedHigh ? "high (480M)" : speed == kUSBDeviceSpeedFull ? "full (12M)" : "other", cfg);
	if (cfg == 0) {
		kr = (*dev)->SetConfiguration(dev, 1);
		printf("P0 SetConfiguration(1): 0x%08x %s\n", kr, kr_name(kr));
	}

	IOUSBFindInterfaceRequest req = { kIOUSBFindInterfaceDontCare, kIOUSBFindInterfaceDontCare,
					  kIOUSBFindInterfaceDontCare, kIOUSBFindInterfaceDontCare };
	io_iterator_t it = 0;
	(*dev)->CreateInterfaceIterator(dev, &req, &it);
	io_service_t isvc = IOIteratorNext(it);
	IOObjectRelease(it);
	Intf intf = NULL;
	if (isvc) {
		IOCFPlugInInterface **ip = NULL;
		IOCreatePlugInInterfaceForService(isvc, kIOUSBInterfaceUserClientTypeID, kIOCFPlugInInterfaceID, &ip, &score);
		IOObjectRelease(isvc);
		if (ip) {
			(*ip)->QueryInterface(ip, CFUUIDGetUUIDBytes(kIOUSBInterfaceInterfaceID300), (LPVOID *)&intf);
			(*ip)->Release(ip);
		}
	}
	if (!intf) { printf("P0 no interface found\n"); goto out_dev; }
	kr = (*intf)->USBInterfaceOpen(intf);
	printf("P0 USBInterfaceOpen: 0x%08x %s\n", kr, kr_name(kr));
	if (kr) goto out_intf;

	UInt8 nep = 0, in_pipe = 0, out_pipe = 0, inum = 0;
	(*intf)->GetInterfaceNumber(intf, &inum);
	(*intf)->GetNumEndpoints(intf, &nep);
	for (UInt8 p = 1; p <= nep; p++) {
		UInt8 dir, num, type, interval; UInt16 mps;
		(*intf)->GetPipeProperties(intf, p, &dir, &num, &type, &mps, &interval);
		printf("P0 pipe %u: ep 0x%02x %s %s maxPacket %u\n", p, num | (dir == kUSBIn ? 0x80 : 0),
		       dir == kUSBIn ? "IN" : "OUT", type == kUSBBulk ? "bulk" : "other", mps);
		if (type == kUSBBulk && dir == kUSBIn) in_pipe = p;
		if (type == kUSBBulk && dir == kUSBOut) out_pipe = p;
	}
	if (!in_pipe || !out_pipe) { printf("P0 bulk pipes not found\n"); goto out_close; }

	listen_in(intf, in_pipe, 2000, "P1 passive listen");
	IOUSBDevRequestTO dtr = { 0x21, 0x22, 0x0001, inum, 0, NULL, 0, 1000, 1000 };
	kr = (*dev)->DeviceRequestTO(dev, &dtr);
	printf("P2 SET_CONTROL_LINE_STATE(DTR=1): 0x%08x %s\n", kr, kr_name(kr));
	listen_in(intf, in_pipe, 1000, "P3 passive listen");
	kr = send_allowed(intf, out_pipe, "\r");
	printf("P4 bulk OUT \"\\r\": 0x%08x %s\n", kr, kr_name(kr));
	if (kr == kIOUSBTransactionTimeout)
		(*intf)->ClearPipeStallBothEnds(intf, out_pipe);
	listen_in(intf, in_pipe, 2000, "P5 passive listen");

out_close:
	(*intf)->USBInterfaceClose(intf);
out_intf:
	(*intf)->Release(intf);
out_dev:
	(*dev)->USBDeviceClose(dev);
	(*dev)->Release(dev);
	return 0;
}
