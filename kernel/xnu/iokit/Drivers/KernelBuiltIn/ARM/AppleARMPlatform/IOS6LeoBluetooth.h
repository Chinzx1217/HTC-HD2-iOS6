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
/* HTC HD2 BCM4329 Bluetooth core on UART1DM: polled bring-up self-test.
 * Thread context only (sleeps). Powers the chip, sends HCI Reset and HCI Read
 * Local Version at 115200 8N1, writes a text report into out (always NUL
 * terminated when cap > 0), powers the chip off again. Refuses to run while
 * the driver has the port open; it leaves the chip off, so a patch loaded by
 * BlueTool is gone afterwards.
 * Returns 0 when both replies are complete with status 0, otherwise:
 *  -1 arguments, already running or port in use   -2 register mapping
 *  -3 proc_comm broker                -4 TLMM pin configuration
 *  -5 UART1DM clock                   -6 transmit stuck
 *  -7 no reply to HCI Reset           -8 HCI Reset refused
 *  -9 no reply to Read Local Version -10 Read Local Version refused */
int ios6leo_bt_selftest(char *out, unsigned cap);
/* One line of driver state and counters (any context that may take a mutex). */
void ios6leo_bt_status(char *out, unsigned cap);
#ifdef __cplusplus
}
#endif
#endif
