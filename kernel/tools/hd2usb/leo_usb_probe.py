#!/usr/bin/env python3
"""Read-only USB transport probe for the HTC HD2 (Leo) bootloader (HSPL).

Talks to the device directly through libusb-1.0 (ctypes, no extra packages),
bypassing the ipaq tty layer, and reports at the USB level what happens:

  P0  device/endpoint facts as the host stack sees them (speed, max packet)
  P1  passive listen on bulk IN 0x81 (2 s)                     - sends nothing
  P2  SET_CONTROL_LINE_STATE(DTR=1), the class request the Linux ipaq driver
      also sends on every open (copied there from Windows USB sniffs)
  P3  passive listen (1 s)
  P4  ONE bulk OUT transfer of a single carriage return, 1 s timeout
      -> distinguishes "accepted" / timeout (device NAKs) / stall / error
  P5  passive listen (2 s)

Nothing else can be sent: every OUT payload must be in ALLOWED_OUT, which
contains only b"\\r". A carriage return at an SPL prompt only re-prints the
prompt. No 'info', 'ruustart', 'password', 'wdata', 'ruurun', 'ResetDevice'
or 'task' command exists in this file. The kernel driver is re-attached at the
end.

Usage (in the Ubuntu VM, phone on the tricolour screen showing "USB"):
    python3 leo_usb_probe.py            # needs rw access to the usbfs node
"""
import ctypes as C
import sys
import time

VID, PID = 0x0BB4, 0x00CE
EP_IN, EP_OUT, IFACE = 0x81, 0x02, 0
ALLOWED_OUT = {b"\r"}

ERR = {0: "OK", -1: "IO", -2: "INVALID_PARAM", -3: "ACCESS", -4: "NO_DEVICE",
       -5: "NOT_FOUND", -6: "BUSY", -7: "TIMEOUT (device did not complete: NAK)",
       -8: "OVERFLOW", -9: "PIPE (endpoint stalled)", -10: "INTERRUPTED",
       -11: "NO_MEM", -12: "NOT_SUPPORTED", -99: "OTHER"}
SPEED = {0: "unknown", 1: "low (1.5M)", 2: "full (12M)", 3: "high (480M)", 4: "super"}

lib = C.CDLL("libusb-1.0.so.0")
lib.libusb_open_device_with_vid_pid.restype = C.c_void_p
lib.libusb_open_device_with_vid_pid.argtypes = [C.c_void_p, C.c_uint16, C.c_uint16]
lib.libusb_get_device.restype = C.c_void_p
lib.libusb_get_device.argtypes = [C.c_void_p]
for f in ("libusb_get_device_speed", "libusb_get_bus_number", "libusb_get_device_address"):
    getattr(lib, f).argtypes = [C.c_void_p]
lib.libusb_get_max_packet_size.argtypes = [C.c_void_p, C.c_ubyte]
for f in ("libusb_kernel_driver_active", "libusb_detach_kernel_driver",
          "libusb_attach_kernel_driver", "libusb_claim_interface", "libusb_release_interface"):
    getattr(lib, f).argtypes = [C.c_void_p, C.c_int]
lib.libusb_bulk_transfer.argtypes = [C.c_void_p, C.c_ubyte, C.c_void_p, C.c_int,
                                     C.POINTER(C.c_int), C.c_uint]
lib.libusb_control_transfer.argtypes = [C.c_void_p, C.c_uint8, C.c_uint8, C.c_uint16,
                                        C.c_uint16, C.c_void_p, C.c_uint16, C.c_uint]
lib.libusb_close.argtypes = [C.c_void_p]
lib.libusb_init.argtypes = [C.POINTER(C.c_void_p)]
lib.libusb_exit.argtypes = [C.c_void_p]


def e(rc):
    return "%d %s" % (rc, ERR.get(rc, "?")) if rc < 0 else str(rc)


def listen(h, seconds, label):
    end, got = time.time() + seconds, b""
    buf = C.create_string_buffer(512)
    n = C.c_int(0)
    last = None
    while time.time() < end:
        rc = lib.libusb_bulk_transfer(h, EP_IN, buf, 512, C.byref(n), 250)
        if n.value:
            got += buf.raw[:n.value]
        if rc not in (0, -7):
            last = rc
            break
    print("%s: received %d bytes%s" % (label, len(got), "" if last is None else ", stopped with " + e(last)))
    if got:
        print("    hex  :", got[:256].hex())
        print("    ascii:", repr(got[:256]))
    return got


def send(h, data):
    if data not in ALLOWED_OUT:
        raise SystemExit("refusing to send %r: not in the read-only allow-list" % data)
    n = C.c_int(0)
    rc = lib.libusb_bulk_transfer(h, EP_OUT, C.c_char_p(data), len(data), C.byref(n), 1000)
    print("P4 bulk OUT %r: rc=%s, transferred=%d/%d" % (data, e(rc), n.value, len(data)))
    return rc


def main():
    ctx = C.c_void_p()
    if lib.libusb_init(C.byref(ctx)):
        raise SystemExit("libusb_init failed")
    h = lib.libusb_open_device_with_vid_pid(ctx, VID, PID)
    if not h:
        raise SystemExit("cannot open %04x:%04x (not attached to this VM, or no rw access to its usbfs node)" % (VID, PID))
    dev = lib.libusb_get_device(h)
    print("P0 device bus %d addr %d speed %s; maxpacket IN %d OUT %d" % (
        lib.libusb_get_bus_number(dev), lib.libusb_get_device_address(dev),
        SPEED.get(lib.libusb_get_device_speed(dev), "?"),
        lib.libusb_get_max_packet_size(dev, EP_IN), lib.libusb_get_max_packet_size(dev, EP_OUT)))
    detached = False
    if lib.libusb_kernel_driver_active(h, IFACE) == 1:
        rc = lib.libusb_detach_kernel_driver(h, IFACE)
        print("P0 detach kernel driver (ipaq): %s" % e(rc))
        if rc:
            raise SystemExit("cannot detach ipaq; run: sudo modprobe -r ipaq")
        detached = True
    rc = lib.libusb_claim_interface(h, IFACE)
    print("P0 claim interface 0: %s" % e(rc))
    try:
        if rc == 0:
            listen(h, 2, "P1 passive listen")
            rc = lib.libusb_control_transfer(h, 0x21, 0x22, 0x0001, IFACE, None, 0, 1000)
            print("P2 SET_CONTROL_LINE_STATE(DTR=1): %s" % e(rc))
            listen(h, 1, "P3 passive listen")
            send(h, b"\r")
            listen(h, 2, "P5 passive listen")
    finally:
        lib.libusb_release_interface(h, IFACE)
        if detached:
            print("restore kernel driver: %s" % e(lib.libusb_attach_kernel_driver(h, IFACE)))
        lib.libusb_close(h)
        lib.libusb_exit(ctx)


if __name__ == "__main__":
    sys.exit(main())
