/* sysctl kern.leosmi: "Faster Picture without flicker" of the page "HTC HD2", the same as serial "fps smi 0|1".
 * Read: anybody, struct leo_smi_state. Write: root or the Settings app, struct leo_smi_set, on = 0 or 1.
 * A write can wait for pictures on their way, and the first "1" of a start tests the memory: never call it on the main thread.
 * Nothing is stored: after a start it is what the boot argument leo_smi says (without it: off).
 * The same file is used by the kernel and by the page. Own code. */
#ifndef LEO_SMI_H
#define LEO_SMI_H
enum { LEO_SMI_VERSION = 1 };
enum { LEO_SMI_DONE = 0, LEO_SMI_NOT_NOW = -3, LEO_SMI_BAD_MEMORY = -4 };       /* -3: Faster Picture is off, or try again; -4: not before the next start */
struct leo_smi_set { unsigned int version, on; };
struct leo_smi_state {
	unsigned int version, have;             /* have 0: not in this kernel or leo_show3 is not set, hide the row */
	unsigned int wanted, in_use;            /* wanted 1 and in_use 0: waits until Faster Picture is on */
	int last_result;                        /* LEO_SMI_... of the last write, 0 before the first one */
	unsigned int mode;                      /* 2 = Faster Picture is on; "on" is only taken then, "off" always */
};
#endif
