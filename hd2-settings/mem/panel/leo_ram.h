/* PROPOSAL, no kernel has it yet: sysctl kern.leoram, the choice "Standard / Large" for the RAM that iOS manages.
 * The page asks for this node; without it, or while `have` is 0, the choice is not shown. The sizes in MB come from the kernel,
 * the page has no figure of its own: a size may be set in `large` only after it was proven on the phone. Own code.
 *
 * WHY IT IS NOT A SIMPLE SWITCH
 * The size is decided before iOS and before the card can be read: by four instructions in the booter (first 64 KB of the zImage,
 * tools\kmem.py: 0x20000000 + 231 MB or 0x12000000 + 452 MB) and by leo_ram= in the argument slot of the kernel. The guard record
 * in HD2SAVE.BIN is read by leo-wifi-dhcp, long after that. So the record can say afterwards that a start failed, but it
 * cannot choose the window of the start that is just beginning.
 * Writing both places in the zImage on the card from the phone is no way: a failed start then finds the large window again,
 * for ever, and only a PC helps. That is the opposite of falling back by itself.
 *
 * HOW IT CAN WORK: the zImage on the card is never changed and always means Standard; Large is asked for once, for one start.
 *  1. Every start from power-off is Standard. The daemon finds "Large wanted, not failed" in the record, writes "trying" into it
 *     (as the GPU guard does: written, read back, and only then on), then the kernel puts a one-time mark into RAM that
 *     a restart does not clear, and restarts the phone.
 *  2. The booter looks for the mark, clears it first, and then uses the large window and hands over leo_ram=<large>.
 *     No mark, or a wrong check sum: Standard.
 *  3. Large ran well for some minutes, or was shut down in good order: "fine". Any crash or hang: the mark is gone, so the next
 *     start is Standard by itself. The daemon finds "trying", writes "failed", the page says so, and nothing tries again until
 *     the user chooses Large again.
 *  Price: with Large on, a start from power-off takes one start more. If the mark does not live through the restart, the
 *  daemon must see that this start is Standard although "trying" was written, and must stop: at most one extra restart, never a circle.
 *
 * WHAT IS MISSING
 *  a. Proof on the phone that the large window is sound: `ramtest look`, `fill`, `check`, then starts by hand with a zImage made by
 *     memory\window.py, with radio, camera, Wi-Fi and GPU in use. 231 MB is all that has run so far; 452 is only the limit in our notes.
 *  b. A place in RAM that lives through a restart by way of MAGLDR. Not known. `ramtest check` cannot tell today: it forgets at a
 *     restart which megabytes it filled. It needs a word like "check all".
 *  c. That MAGLDR starts iOS again by itself after a restart, without a key.
 *  d. A changed booter (source: dependencies\hd2-boot-tools): look for the mark, two windows, the extra argument. Until now the
 *     first 64 KB are RUN55's, and pack-zimage.py insists on it. The booter's own checks of the window (heap, handoff record)
 *     need both sizes.
 *  e. In the kernel: this node, the mark, the restart. In the daemon: a record of its own behind the test features' record in sector 0
 *     of HD2SAVE.BIN, with tests as for the GPU guard (a power cut in every write).
 *  Simple step before all that, with the fallback in the user's hand: a second folder on the card with a large zImage, chosen in
 *  MAGLDR's menu. XNUNEW stays as it is and starts as always. */
#ifndef LEO_RAM_H
#define LEO_RAM_H
enum { LEO_RAM_VERSION = 1 };
struct leo_ram_state {
	unsigned int version, have;     /* have: this kernel and booter can do it and `large` was proven */
	unsigned int now, small, large; /* MB */
	unsigned int failed;            /* the last start with `large` did not end well */
	unsigned int spare[2];
};
#endif
