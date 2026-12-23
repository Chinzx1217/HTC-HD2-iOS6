/*
 * RECONSTRUCTED — replace if the original header surfaces.
 *
 * The xnu-hd2 publication exports this header (pexpert/pexpert/arm/Makefile)
 * and pexpert/arm/pe_qsd8250_leo.c consumes it, but the file itself was not
 * published. Layout and constants are derived from every use in this tree;
 * values the code merely compares against loader output (magic, property
 * name, pixel-format code, stage base) are fixed here and must match
 * tools/leo-loader. See docs/leo-build-notes.md.
 *
 * Contract: the cLK-entered Leo loader places one 128-byte handoff record in
 * the device tree at /chosen/<IOS7LAB_LEO_DT_PROPERTY>, describing the state
 * it left the machine in when it jumped to the XNU entry point.
 */
#ifndef _PEXPERT_ARM_LEO_HANDOFF_H_
#define _PEXPERT_ARM_LEO_HANDOFF_H_

#include <stdint.h>

#define IOS7LAB_LEO_MAGIC           0x484f454cU  /* 'LEOH' little-endian */
#define IOS7LAB_LEO_VERSION         1U           /* PE_init_SocSupport_stub: version==1 */
#define IOS7LAB_LEO_HANDOFF_BYTES   128U         /* static size assert + DT size check */
#define IOS7LAB_LEO_FLAGS           3U           /* PE_init_SocSupport_stub: flags==3 */
#define IOS7LAB_LEO_MACHINE         2524U        /* Linux mach-type MACH_TYPE_HTCLEO */
#define IOS7LAB_LEO_DT_PROPERTY     "ios7lab-leo-handoff"

/*
 * SCTLR bits that must be clear on XNU entry: MMU (M), D-cache (C),
 * big-endian exceptions (EE), TEX remap (TRE; locore.s refuses inherited
 * remapping), access-flag enable (AFE) and Thumb exceptions (TE).
 */
#define IOS7LAB_LEO_SCTLR_REJECT    0x72000005U

/* MDP (display processor) register block; locore.s identity-maps this 1 MB
 * section and the PE reads DMA_P registers at +0x90000..+0x90010. */
#define IOS7LAB_LEO_MDP_PHYSICAL    0xaa200000U
#define IOS7LAB_LEO_MDP_MAP_BYTES   0x00100000U

/* Early framebuffer window: the SMI aperture locore.s identity-maps
 * (3 x 1 MB sections from 0x03800000). The 480x800 RGB565 frame (768000
 * bytes) must lie wholly inside it. */
#define IOS7LAB_LEO_EARLY_FB_LOW    0x03800000U
#define IOS7LAB_LEO_EARLY_FB_HIGH   0x03b00000U

/* Room arm_vm_init consumes after topOfKernelData before the VM is up:
 * 2 x L1 (32 KB) + identity L2 (<= 1 MB for 1 GB) + managed L2 (1 MB) +
 * vector page table, rounded up generously. */
#define IOS7LAB_LEO_EARLY_VM_RESERVE 0x00400000U

/* Pixel-format code for the handoff's pixel_format field ('R565'). */
#define IOS7LAB_LEO_RGB565          0x35363552U

/* On-screen checkpoint code base: XNU stages 6..10 render as 0x5006..0x500a
 * (four hex digits), following loader stages 1..5. */
#define IOS7LAB_LEO_STAGE_BASE      0x5000U

typedef struct ios7lab_leo_handoff {
	/* identity */
	uint32_t magic;                 /* IOS7LAB_LEO_MAGIC */
	uint32_t version;               /* IOS7LAB_LEO_VERSION */
	uint32_t bytes;                 /* IOS7LAB_LEO_HANDOFF_BYTES */
	uint32_t flags;                 /* IOS7LAB_LEO_FLAGS */
	uint32_t machine;               /* r1 from cLK: 2524 */
	/* CPU state at XNU entry */
	uint32_t entry_sctlr;
	uint32_t entry_cpsr;            /* must be SVC, ARM state, A/I/F as set: (cpsr & 0x23f) == 0x13 */
	/* ATAGs as received from cLK (r2) */
	uint32_t entry_atags;
	uint32_t atags_end;
	/* loader image (also the start of the initrd it was loaded as) */
	uint32_t loader_start;
	uint32_t loader_end;
	uint32_t initrd_start;
	uint32_t initrd_end;
	/* memory plan handed to XNU (matches boot_args) */
	uint32_t memory_base;           /* == boot_args.physBase */
	uint32_t memory_bytes;          /* == boot_args.memSize */
	uint32_t top_of_kernel_data;    /* == boot_args.topOfKernelData */
	uint32_t kernel_extent;         /* bytes of the loaded kernel image */
	/* display as programmed by the loader */
	uint32_t mdp_physical;          /* IOS7LAB_LEO_MDP_PHYSICAL */
	uint32_t dma_config;            /* MDP DMA_P_CONFIG (+0x90000) */
	uint32_t dma_size;              /* (800 << 16) | 480 */
	uint32_t dma_address;           /* == boot_args.Video.v_baseAddr */
	uint32_t dma_stride;            /* 960 */
	uint32_t dma_xy;                /* 0 */
	uint32_t width;                 /* 480 */
	uint32_t height;                /* 800 */
	uint32_t row_bytes;             /* 960 */
	uint32_t pixel_format;          /* IOS7LAB_LEO_RGB565 */
	uint32_t framebuffer_bytes;     /* 768000 */
	/* loader progress */
	uint32_t checkpoint_count;      /* loader stages completed: 5 */
	uint32_t reserved0;             /* must be 0 */
	uint32_t reserved1;             /* must be 0 */
	uint32_t reserved2;             /* pad to 128 bytes; must be 0 */
} ios7lab_leo_handoff;

#endif /* _PEXPERT_ARM_LEO_HANDOFF_H_ */
