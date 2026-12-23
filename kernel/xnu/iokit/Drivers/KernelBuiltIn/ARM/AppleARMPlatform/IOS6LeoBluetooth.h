#ifndef IOS6_LEO_BLUETOOTH_H
#define IOS6_LEO_BLUETOOTH_H
#ifdef __cplusplus
class IOService;
extern "C" {
/* HTC HD2 BCM4329 Bluetooth transport for the stock BTServer / BlueTool.
 * Does nothing unless boot-arg leo_bt=1 is set. Then it publishes
 *   IOService "bluetooth" (IODeviceTree plane too): local-mac-address,
 *     transport-speed
 *   /dev/cu.bluetooth, /dev/uart.bluetooth   (tty on UART1DM)
 *   /dev/btwake, /dev/btreset, /dev/btpoweroff
 *   kernel control "com.apple.uart.bluetooth"
 * and starts one worker thread that sleeps until a port is opened.
 * Boot-args: leo_bt=1, leo_bt_addr=xx:xx:xx:xx:xx:xx, leo_bt_speed=<baud>
 * (transport-speed, default 921600). Call once, from the platform expert. */
void ios6leo_register_bluetooth(IOService *platform);
#endif
/* HTC HD2 BCM4329 Bluetooth chip test on UART1DM, polled. Thread context only
 * (sleeps); at most about 40 s, with a scan about 70 s. Calls emit() with one
 * finished text line per step while it runs. Steps: GPIO setup, UART clock, UART
 * loopback, chip power, HCI Reset, version, address, firmware patch, version,
 * name, 921600 baud, optional inquiry. Then the chip is powered off again.
 * Never touches the Wi-Fi lines (GPIO 129, 152). Refuses to run while the
 * driver has the port open.
 * Returns 0, or
 *  -1 arguments, already running or port in use   -2 register mapping
 *  -3 proc_comm broker                -5 UART1DM clock gate closed
 *  -6 transmit stuck                  -7 no reply to HCI Reset
 *  -8 HCI Reset refused               -9 Read Local Version failed
 * -11 patch download failed          -12 chip silent after the patch
 * -13 921600 baud failed             -14 inquiry failed */
enum { IOS6LEO_BT_ROM_ONLY = 1 /* no patch */, IOS6LEO_BT_SCAN = 2 /* look for devices */ };
int ios6leo_bt_test(void (*emit)(const char *line), unsigned mode);
/* One line of driver state and counters (any context that may take a mutex). */
void ios6leo_bt_status(char *out, unsigned cap);
#ifdef __cplusplus
}
#endif
#endif
