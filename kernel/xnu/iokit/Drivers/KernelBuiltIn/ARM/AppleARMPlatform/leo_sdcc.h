#ifndef IOS7LEO_SDCC_H
#define IOS7LEO_SDCC_H
#include <stdint.h>
#ifdef __cplusplus
extern "C" {
#endif
enum leo_sd_region { LEO_SDCC, LEO_PROC, LEO_CSR, LEO_CLOCK };
enum leo_sd_result { LEO_SD_OK=0, LEO_SD_ARGUMENT=-1, LEO_SD_TIMEOUT=-2,
 LEO_SD_RPC_BUSY=-3, LEO_SD_RPC_FAILED=-4, LEO_SD_RPC_UNCERTAIN=-5,
 LEO_SD_COMMAND=-6, LEO_SD_DATA=-7, LEO_SD_PROTOCOL=-8, LEO_SD_SHORT=-9,
 LEO_SD_FAULTED=-10, LEO_SD_CLOCK=-11, LEO_SD_WRITE_PROTECTED=-12,
 LEO_SD_NO_MEMORY=-13 };
/* Callbacks are serialized by the owner. Every native read/write callback uses
 * architectural device ordering (DSB), for all four regions. now_ns is genuine monotonic time;
 * delay_us must wait at least the requested interval and return on clock fault.
 * poll_bound additionally prevents a stalled timer from creating an infinite loop. */
struct leo_sd_io {
 void *cookie;
 uint32_t (*read)(void *,unsigned,unsigned);
 void (*write)(void *,unsigned,unsigned,uint32_t);
 uint64_t (*now_ns)(void *);
 int (*delay_us)(void *,uint32_t);
 uint32_t poll_bound;
 /* Native owners use the common mailbox broker; NULL retains portable PAL. */
 int (*rpc)(void *,uint32_t,uint32_t *,uint32_t *,uint32_t *);
 void (*clock_mask)(void *,uint32_t,uint32_t);
 /* Optional: `words` consecutive reads of the SDCC data FIFO (offset 0x80)
  * into out, device ordering kept around the whole burst. NULL: read(). */
 void (*read_fifo)(void *,uint32_t *out,unsigned words);
};
/* wide_result: why the data bus is, or is not, four bits wide. */
enum leo_sd_wide { LEO_SD_WIDE_ACTIVE=0, /* 4-bit, self-test passed */
 LEO_SD_WIDE_DISABLED=1,   /* owner did not set wide_enable (boot-arg) */
 LEO_SD_WIDE_NOT_TRIED=2,  /* CMD18 self-test did not pass, nothing attempted */
 LEO_SD_WIDE_SCR=3,        /* ACMD51 (SCR read) failed */
 LEO_SD_WIDE_UNSUPPORTED=4,/* card SCR has no 4-bit bus width */
 LEO_SD_WIDE_ACMD6=5,      /* card rejected ACMD6 */
 LEO_SD_WIDE_HOST=6,       /* controller MCI_CLK wide-bus read-back differs */
 LEO_SD_WIDE_READ=7,       /* 4-bit self-test read failed (CRC, timeout...) */
 LEO_SD_WIDE_MISMATCH=8,   /* 4-bit self-test data differs from 1-bit */
 LEO_SD_WIDE_RUNTIME=9,    /* later 4-bit transfer failed: back on 1-bit */
 LEO_SD_WIDE_TESTDATA=10   /* reference sectors too uniform to prove 4 lines */
};
struct leo_sd_card {
 struct leo_sd_io io;
 uint64_t sectors;
 uint32_t cid[4],csd[4],rca,ocr;
 uint32_t stage,command,status,rpc_status,last_rpc_command,last_rpc_arg1,last_rpc_arg2;
 uint32_t requested_clock_hz,requested_selector,csd_transfer_hz;
 int slow_read0_ok,transfer_clock_attempted,fast_read0_verified;
 int high_capacity,csd_write_protected,initialized,faulted,rpc_uncertain;
 uint32_t write_attempts,write_words,write_completed;
 int write_result;
 /* CMD18 read path (leo_sd_fast_setup): multi_block_ok only after a read-back
  * self-test; restarts counts full re-initialisations after a failed CMD18.
  * diag_* describe the last failed CMD18 (STATUS, words read, DATA_COUNT
  * left, CMD12 result). */
 uint32_t multi_failures,multi_reads,restarts;
 int multi_block_ok,fast_result,last_multi_error;
 uint32_t diag_status,diag_words,diag_left;int diag_stop;
 /* 4-bit data bus, attempted by leo_sd_fast_setup only when the owner set
  * wide_enable and the 1-bit CMD18 self-test passed (cmd18_verified).
  * bus_width is 1 or 4; wide_result an enum leo_sd_wide; wide_error/
  * wide_status the driver error and STATUS of the step that failed; scr the
  * two SCR words as read from the FIFO. burst (16 words per poll when the
  * FIFO is full, through io.read_fifo) is on only together with 4-bit;
  * full_bursts counts them. stall_test is set during the self-test only. */
 uint32_t bus_width,scr[2],wide_status,full_bursts;
 int wide_enable,wide_result,wide_error,cmd18_verified,burst,stall_test;
};
/* Largest CMD18 transfer issued by leo_sd_read_sectors (64 KiB). */
#define LEO_SD_MULTI_MAX 128U
void leo_sd_init(struct leo_sd_card *,const struct leo_sd_io *);
int leo_sd_start(struct leo_sd_card *);
int leo_sd_read_sector(struct leo_sd_card *,uint64_t,uint8_t [512]);
/* Private owned-log capability caller only; never the ordinary raw-media path.
 * Exactly one512B CMD24, DATAEND+count0+emptyFIFO and actual CMD13 ready/TRAN.
 * Any issued fault remains latched; no reset/automatic retry or writeback claim. */
int leo_sd_write_sector(struct leo_sd_card *,uint64_t,const uint8_t [512]);
/* Cached CSD maximum:0 means unusable/reserved advertisement, not measured Hz. */
uint32_t leo_sd_csd_transfer_rate(const uint32_t [4]);
/* Startup only, owner mutex held. Actual successful slow read0 must precede this
 * single attempt. Unsupported advertisement stays slow; all issued errors latch.
 * Successful fast request requires CMD13 + full read0 matching slow_reference. */
int leo_sd_transfer_clock(struct leo_sd_card *,const uint8_t slow_reference[512]);
/* Startup only, owner mutex held, after a verified 25 MHz transfer clock.
 * Reads `sectors` sectors of the first FAT singly as the reference, then
 * enables CMD18 only if its read-back matches. If not, the card is fully
 * re-initialised along the boot path and single-block reads re-verified;
 * only a failed reference read or re-initialisation is an error (fault).
 * With wide_enable set and CMD18 accepted it then tries the 4-bit data bus
 * (ACMD51 SCR check, ACMD6, MCI_CLK wide-bus bit) and keeps it only if
 * single-block and CMD18 reads of the same sectors match the 1-bit
 * reference; otherwise the card is re-initialised (1-bit again) and the
 * CMD18 self-test repeated. wide_result tells which.
 * Buffers: sectors*512 bytes each, 4-byte aligned; 16 <= sectors <= MULTI_MAX. */
int leo_sd_fast_setup(struct leo_sd_card *,uint32_t *reference,uint32_t *scratch,uint32_t sectors);
/* count sectors into a 4-byte aligned buffer: CMD18 when enabled and count>=2,
 * else single-block reads. A runtime CMD18 failure disables CMD18, restarts
 * the card on the boot path and serves the request with single-block reads.
 * In 4-bit mode the first failure (CMD18, CMD17 or CMD24) only leaves 4-bit:
 * restart, 1-bit, CMD18 still on, the transfer repeated once. */
int leo_sd_read_sectors(struct leo_sd_card *,uint64_t sector,uint32_t count,uint32_t *words);
/* Exposed for the same portable host fixture and single-owner native startup. */
int leo_sd_rpc(struct leo_sd_card *,uint32_t,uint32_t *,uint32_t *);
#ifdef __cplusplus
}
#endif
#endif
