#if defined(BOARD_CONFIG_QSD8250_LEO)
/*
 * HTC HD2 (QSD8250) BCM4329 Bluetooth core: UART1DM bring-up, chip power, a
 * polled chip test (ios6leo_bt_test(), USB debug monitor `bt`, thread
 * context) and, in the second half of the file, the transport driver for the
 * stock BTServer / BlueTool. Nothing is registered or started at boot unless
 * boot-arg leo_bt=1 is set.
 *
 * Hardware facts and their sources:
 *  - UART1DM at 0xA0200000 (msm_iomap-8x50.h MSM_UART1DM_PHYS), register map
 *    of msm_serial_hs_hwreg.h. Used WITHOUT the data mover (DMEN=0) and with
 *    IMR=0: programmed I/O as in lk platform/msm_shared/uart_dm.c (NCF_TX +
 *    TF words out; RF words in, the last partial word arrives with the stale
 *    event and RX_TOTAL_SNAP gives the valid byte count).
 *  - UART1DM clock: clock-wince.c new_clk_set_rate/new_clk_enable, AMSS clock
 *    78 through proc_comm PCOM_CLK_REGIME_SEC_SEL_SPEED (58) speed 2
 *    (7.3728 MHz) and PCOM_CLK_REGIME_SEC_ENABLE (50). CSR 0xCC then divides
 *    to 115200 (msm_serial_hs.c msm_hs_set_bps_locked, uartclk 7372800).
 *  - Pins (board-htcleo.h, bt_gpio_table in board-htcleo.c, all through
 *    PCOM_RPC_GPIO_TLMM_CONFIG_EX = 37): 43 RTS, 44 CTS, 45 RX, 46 TX
 *    function 2 pull-up 8 mA; 146 BT_RESET_N, 128 BT_SHUTDOWN_N, 57
 *    BT_CHIP_WAKE outputs, 37 BT_HOST_WAKE input, function 0 pull-down 4 mA.
 *  - Power (board-htcleo-rfkill.c): on = RESET_N 1 then SHUTDOWN_N 1,
 *    off = SHUTDOWN_N 0 then RESET_N 0. CHIP_WAKE is active high
 *    (bcm_bt_lpm.c).
 *  - GPIO shadow registers (gpio_hw.h, QSD8X50): GPIO1 0xA9000800 OUT_2 +0x04
 *    (43..67), OUT_6 +0x14 (122..152), OE = OUT + 0x20; GPIO2 0xA9100C00 IN_1
 *    +0x20 (16..42). Same masked IRQ-off update the Wi-Fi driver uses for
 *    GPIO 129 in OUT_6.
 *
 *  - The modem answers PCOM 37 for some of these pins with status 5 (function
 *    returned false). config_gpio_table() in gpio.c drops the result, so a
 *    refusal is logged and never fatal here either. The same goes for the
 *    clock calls (clock-wince.c drops those results too), except that no UART
 *    register is touched while the clock gate itself reads as closed:
 *    GLBL_CLK_ENA 0xA8600000 bit 17 (clock-wince.c msm_clock_parameters).
 *  - Wi-Fi shares the chip, not the lines: its GPIOs are 129 (shutdown) and
 *    152 (interrupt), its clock is SDCC1. Nothing here writes those; GPIO 128
 *    and 146 sit in the same shadow register as 129, hence the masked update
 *    with interrupts off.
 *
 * Every wait is bounded. The chip test powers the Bluetooth part off and
 * releases the UART clock again before returning.
 */
extern "C" {
#include <sys/param.h>
#include <sys/systm.h>
#include <sys/conf.h>
#include <sys/tty.h>
#include <sys/ttycom.h>
#include <sys/termios.h>
#include <sys/errno.h>
#include <sys/fcntl.h>
#include <sys/proc.h>
#include <sys/kern_control.h>
#include <sys/kpi_mbuf.h>
#include <miscfs/devfs/devfs.h>
}
#include <IOKit/IOLib.h>
#include <IOKit/IOLocks.h>
#include <IOKit/IOService.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <libkern/OSAtomic.h>
#include <pexpert/pexpert.h>
#include <mach/mach_time.h>
#include <machine/machine_routines.h>
#include <kern/clock.h>
#include "IOS6LeoBackgroundThread.h"
#include "IOS6LeoProcComm.h"
#include "IOS6LeoBluetooth.h"

enum{U_MR1=0x00,U_MR2=0x04,U_SR=0x08,U_CSR=0x08,U_CR=0x10,U_IMR=0x14,U_ISR=0x14,U_IPR=0x18,U_TFWR=0x1c,U_RFWR=0x20,
 U_HCR=0x24,U_DMRX=0x34,U_SNAP=0x38,U_IRDA=0x38,U_DMEN=0x3c,U_NCF_TX=0x40,U_TF=0x70,U_RF=0x70};
enum{SR_RXRDY=1U<<0,SR_TXRDY=1U<<2,SR_TXEMT=1U<<3,SR_OVERRUN=1U<<4,ISR_RXSTALE=1U<<3,ISR_CTS=1U<<6};
enum{CR_RX_EN=0x01,CR_RX_DIS=0x02,CR_TX_EN=0x04,CR_TX_DIS=0x08,CR_RESET_RX=0x10,CR_RESET_TX=0x20,CR_RESET_ERR=0x30,
 CR_RESET_BREAK=0x40,CR_RESET_CTS=0x70,CR_RESET_STALE=0x80,CR_RFR_LOW=0xd0,CR_CLEAR_TX_READY=0x300,
 CR_STALE_ENABLE=0x500,CR_STALE_DISABLE=0x600};
enum{PIN_RTS=43,PIN_CTS=44,PIN_RX=45,PIN_TX=46,PIN_CHIP_WAKE=57,PIN_HOST_WAKE=37,PIN_SHUTDOWN_N=128,PIN_RESET_N=146};
enum{PCOM_TLMM=37,PCOM_CLK_ENABLE=50,PCOM_CLK_DISABLE=51,PCOM_CLK_SPEED=58,PCOM_CLK_KHZ=67,AMSS_UART1DM_CLK=78};

static IOMemoryDescriptor *btDevice[4];static IOMemoryMap *btMap[4];
static volatile uint32_t *btReg[4]; /* 0 UART1DM, 1 GPIO1, 2 GPIO2, 3 clock control (only read) */
static volatile UInt32 btBusy;
static uint32_t rxTaken,rxOverruns;
static uint8_t rxRaw[320];static unsigned rxHave; /* holds one whole HCI event */

static uint32_t rd(unsigned i,unsigned off){__asm__ __volatile__("dsb sy":::"memory");uint32_t v=btReg[i][off/4];__asm__ __volatile__("dsb sy":::"memory");return v;}
static void wr(unsigned i,unsigned off,uint32_t v){btReg[i][off/4]=v;__asm__ __volatile__("dsb sy":::"memory");}
static void masked(unsigned off,uint32_t bit,int on){
 boolean_t irq=ml_set_interrupts_enabled(FALSE);uint32_t old=rd(1,off);wr(1,off,on?old|bit:old&~bit);ml_set_interrupts_enabled(irq);
}
static uint64_t now(void){uint64_t ns=0;(absolutetime_to_nanoseconds)(mach_absolute_time(),&ns);return ns;}
static bool map_hw(void){
 const uint32_t physical[4]={0xa0200000U,0xa9000000U,0xa9100000U,0xa8600000U};
 for(unsigned i=0;i<4;i++){
  if(btReg[i])continue;
  btDevice[i]=IOMemoryDescriptor::withPhysicalAddress(physical[i],4096,kIODirectionInOut);
  btMap[i]=btDevice[i]?btDevice[i]->map(kIOMapInhibitCache):0;
  btReg[i]=btMap[i]?(volatile uint32_t *)btMap[i]->getAddress():0;if(!btReg[i])return false;
 }
 return true;
}
/* Output latch first, then output enable (Linux gpio_direction_output order). */
static void pin(unsigned gpio,int level){
 unsigned out=gpio>=122?0x814U:0x804U;uint32_t bit=1U<<(gpio-(gpio>=122?122U:43U));
 masked(out,bit,level);masked(out+0x20U,bit,1);
}
/* What the pin really reads (GPIO_IN_2 +0x54, GPIO_IN_6 +0x64). */
static unsigned level(unsigned gpio){return (rd(1,gpio>=122?0x864U:0x854U)>>(gpio-(gpio>=122?122U:43U)))&1U;}
static unsigned host_wake(void){return (rd(2,0xc20)>>(PIN_HOST_WAKE-16U))&1U;}
static uint32_t cfg(unsigned gpio,unsigned fn,unsigned out,unsigned pull,unsigned drive){return (gpio<<4)|fn|(out<<14)|(pull<<15)|(drive<<17);}
static int pcom(uint32_t cmd,uint32_t a,uint32_t b,uint32_t *status){return ios6leo_proc_comm(cmd,&a,&b,status);}

/* ---- text report ---- */
struct Report{char *p;unsigned cap,len;};
static void put(Report *r,const char *s){while(*s&&r->len+1<r->cap)r->p[r->len++]=*s++;if(r->cap)r->p[r->len]=0;}
static void hex(Report *r,uint32_t v,unsigned digits){
 char t[9];unsigned n=0;while(digits--)t[n++]="0123456789abcdef"[(v>>(digits*4U))&15U];t[n]=0;put(r,t);
}
static void dec(Report *r,int v){
 char t[12];unsigned n=sizeof(t);uint32_t u=v<0?0U-(uint32_t)v:(uint32_t)v;t[--n]=0;
 do{t[--n]=(char)('0'+u%10U);u/=10U;}while(u);if(v<0)t[--n]='-';put(r,t+n);
}
static void field(Report *r,const char *name,int v){put(r,name);dec(r,v);}

/* ---- UART1DM, programmed I/O ---- */
static void rx_arm(void){wr(0,U_CR,CR_STALE_DISABLE);wr(0,U_CR,CR_RESET_STALE);wr(0,U_DMRX,0xffffffU);wr(0,U_CR,CR_STALE_ENABLE);rxTaken=0;}
static void uart_init(void){
 wr(0,U_IMR,0);wr(0,U_DMEN,0);            /* no interrupt source, no data mover */
 wr(0,U_CSR,0xcc);                         /* 7.3728 MHz / 4 / 16 = 115200 */
 wr(0,U_MR1,0);                            /* no automatic RFR, CTS not gating TX */
 wr(0,U_MR2,0x34);                         /* 8 data bits, 1 stop bit, no parity */
 wr(0,U_IPR,0x1f);                         /* stale after 31 idle character times */
 wr(0,U_TFWR,0);wr(0,U_RFWR,0);wr(0,U_IRDA,0);wr(0,U_HCR,0);
 wr(0,U_CR,CR_RESET_TX);wr(0,U_CR,CR_RESET_RX);wr(0,U_CR,CR_RESET_ERR);wr(0,U_CR,CR_RESET_BREAK);
 wr(0,U_CR,CR_RESET_STALE);wr(0,U_CR,CR_RESET_CTS);wr(0,U_CR,CR_RFR_LOW); /* RFR low: the chip may send */
 wr(0,U_CR,CR_RX_EN);wr(0,U_CR,CR_TX_EN);rx_arm();
}
static void uart_off(void){wr(0,U_CR,CR_STALE_DISABLE);wr(0,U_CR,CR_RX_DIS|CR_TX_DIS);wr(0,U_CR,CR_RESET_RX);wr(0,U_CR,CR_RESET_TX);}
static bool wait_sr(uint32_t bit){ /* at most 100 ms; one byte is 87 us at 115200 */
 for(unsigned n=0;n<2000U;n++){if(rd(0,U_SR)&bit)return true;IODelay(50);}
 return false;
}
static int uart_tx(const uint8_t *bytes,unsigned count){
 if(!wait_sr(SR_TXEMT))return -1;
 wr(0,U_NCF_TX,count);wr(0,U_CR,CR_CLEAR_TX_READY);
 for(unsigned i=0;i<count;i+=4){
  uint32_t word=0;for(unsigned k=0;k<4&&i+k<count;k++)word|=(uint32_t)bytes[i+k]<<(8U*k);
  if(!wait_sr(SR_TXRDY))return -2;
  wr(0,U_TF,word);
 }
 return wait_sr(SR_TXEMT)?0:-3;
}
/* Move what the receiver holds into rxRaw. Whole words are complete; after a
 * stale event RX_TOTAL_SNAP says how many bytes of this transfer are real. */
static void uart_poll(void){
 if(rd(0,U_SR)&SR_OVERRUN){wr(0,U_CR,CR_RESET_ERR);rxOverruns++;}
 bool stale=(rd(0,U_ISR)&ISR_RXSTALE)!=0;uint32_t snap=stale?rd(0,U_SNAP):0;
 for(unsigned guard=0;guard<64U&&(rd(0,U_SR)&SR_RXRDY);guard++){
  uint32_t word=rd(0,U_RF),valid=4;
  if(stale&&snap){valid=snap>rxTaken?snap-rxTaken:0;if(valid>4)valid=4;}
  rxTaken+=4;
  for(uint32_t k=0;k<valid&&rxHave<sizeof(rxRaw);k++)rxRaw[rxHave++]=(uint8_t)(word>>(8U*k));
 }
 if(stale)rx_arm();
}
static void rx_flush(void){for(unsigned n=0;n<4;n++){uart_poll();rxHave=0;}}
/* One H4 event (04, code, length, parameters). Bytes before the 04 are counted
 * as junk and dropped. Returns its length, 0 on timeout. Polls without sleeping
 * while bytes are arriving, so the receive FIFO cannot run over. */
static unsigned rx_event(uint8_t *event,unsigned cap,unsigned timeout_ms,unsigned *junk){
 uint64_t start=now(),limit=(uint64_t)timeout_ms*1000000ULL;unsigned seen=0,quiet=0;
 for(unsigned n=0;n<timeout_ms+4000U;n++){
  uart_poll();
  unsigned skip=0;while(skip<rxHave&&rxRaw[skip]!=0x04)skip++;
  if(skip){*junk+=skip;for(unsigned i=skip;i<rxHave;i++)rxRaw[i-skip]=rxRaw[i];rxHave-=skip;}
  if(rxHave>=3&&rxHave>=3U+rxRaw[2]){
   unsigned length=3U+rxRaw[2],copy=length<cap?length:cap;
   for(unsigned i=0;i<copy;i++)event[i]=rxRaw[i];
   for(unsigned i=length;i<rxHave;i++)rxRaw[i-length]=rxRaw[i];
   rxHave-=length;return copy;
  }
  if(now()-start>=limit)break;
  if(rxHave!=seen){seen=rxHave;quiet=0;}
  if((rxHave||n<30U)&&quiet<100U){quiet++;IODelay(100);}else IOSleep(1);
 }
 return 0;
}

/* ---- chip power ---- */
/* config_gpio_table() reports a refused pin and goes on; so does this. Returns a
 * bit per refused pin (table order), status = the last refusal. */
static int pins_config(uint32_t *status){
 int refused=0;*status=0;
 const uint32_t table[8]={cfg(PIN_RTS,2,1,3,3),cfg(PIN_CTS,2,0,3,3),cfg(PIN_RX,2,0,3,3),cfg(PIN_TX,2,1,3,3),
  cfg(PIN_RESET_N,0,1,1,1),cfg(PIN_SHUTDOWN_N,0,1,1,1),cfg(PIN_CHIP_WAKE,0,1,1,1),cfg(PIN_HOST_WAKE,0,0,1,1)};
 for(unsigned i=0;i<8;i++){
  uint32_t answer=0;int r=pcom(PCOM_TLMM,table[i],0,&answer);
  if(r){refused|=1<<i;*status=answer;IOLog("leo-bt: GPIO %u config %05x refused r=%d status=%u\n",(unsigned)(table[i]>>4)&0x3ffU,(unsigned)table[i],r,(unsigned)answer);}
 }
 return refused;
}
static void chip_power(int on){
 if(on){pin(PIN_CHIP_WAKE,1);pin(PIN_RESET_N,1);pin(PIN_SHUTDOWN_N,1);}
 else{pin(PIN_SHUTDOWN_N,0);pin(PIN_RESET_N,0);pin(PIN_CHIP_WAKE,0);}
}
/* UART1DM clock on at a speed index of clock-wince.c, clk_enable then
 * clk_set_rate as msm_hs_init_clk_locked() does. What the modem says is only
 * logged; what counts is the clock gate. False: gate closed, keep off the UART. */
static bool clock_gate(void){return (rd(3,0)>>17)&1U;}
static bool clock_on(uint32_t speed,int *enabled,int *rated){
 uint32_t status=0;
 *enabled=pcom(PCOM_CLK_ENABLE,AMSS_UART1DM_CLK,0,&status);
 if(*enabled)IOLog("leo-bt: UART1DM clock enable refused r=%d status=%u\n",*enabled,(unsigned)status);
 *rated=pcom(PCOM_CLK_SPEED,AMSS_UART1DM_CLK,speed,&status);
 if(*rated)IOLog("leo-bt: UART1DM clock speed %u refused r=%d status=%u\n",(unsigned)speed,*rated,(unsigned)status);
 return !*enabled||clock_gate();
}
static void clock_off(void){uint32_t status=0;(void)pcom(PCOM_CLK_DISABLE,AMSS_UART1DM_CLK,0,&status);}

/* ---- chip test ---- */
#if __has_include("IOS6LeoBluetoothPayload.inc")
#include "IOS6LeoBluetoothPayload.inc"   /* bcm4329.hcd: records of opcode, length, data */
#define LEO_BT_PATCH_BYTES ((unsigned)sizeof(leo_bt_patch))
#else
static const unsigned char leo_bt_patch[1]={0};
#define LEO_BT_PATCH_BYTES 0U
#endif
typedef void (*BtEmit)(const char *);
static char btLine[320];static BtEmit btEmit;static uint8_t btEvent[260],btCommand[260];
static unsigned btEventLen;static uint8_t btHciStatus;
static Report line(const char *start){Report r={btLine,sizeof(btLine),0};btLine[0]=0;put(&r,start);return r;}
static void say(Report *r){put(r,"\n");btEmit(btLine);}
static void dump(Report *r,const uint8_t *bytes,unsigned count){for(unsigned i=0;i<count;i++){put(r," ");hex(r,bytes[i],2);}}
/* One HCI command and its answer. 0 = Command Complete or Command Status for
 * this opcode with status 0, 1 = no answer, 2 = answer with an error status
 * (btHciStatus), 3 = the transmitter is stuck. Other events are passed over. */
static int hci(const uint8_t *command,unsigned count,unsigned timeout_ms){
 unsigned junk=0;uint64_t start=now();
 rx_flush();btEventLen=0;btHciStatus=0;
 if(uart_tx(command,count))return 3;
 for(unsigned n=0;n<64U;n++){
  uint64_t spent=(now()-start)/1000000ULL;
  if(spent>=timeout_ms)break;
  btEventLen=rx_event(btEvent,sizeof(btEvent),timeout_ms-(unsigned)spent,&junk);
  if(!btEventLen)break;
  if(btEventLen>=7&&btEvent[1]==0x0e&&btEvent[4]==command[1]&&btEvent[5]==command[2]){btHciStatus=btEvent[6];return btHciStatus?2:0;}
  if(btEventLen>=7&&btEvent[1]==0x0f&&btEvent[5]==command[1]&&btEvent[6]==command[2]){btHciStatus=btEvent[3];return btHciStatus?2:0;}
 }
 return 1;
}
static void verdict(Report *r,int answer){
 if(!answer)put(r," ok");
 else if(answer==1){put(r," NO ANSWER (raw");dump(r,rxRaw,rxHave<16U?rxHave:16U);put(r,")");}
 else if(answer==2){put(r," ERROR status ");hex(r,btHciStatus,2);}
 else put(r," TRANSMITTER STUCK");
}
static void line_levels(Report *r){
 field(r," rts=",(int)level(PIN_RTS));field(r," cts=",(int)level(PIN_CTS));field(r," rx=",(int)level(PIN_RX));field(r," tx=",(int)level(PIN_TX));
 field(r," wake=",(int)level(PIN_CHIP_WAKE));field(r," shutdown_n=",(int)level(PIN_SHUTDOWN_N));field(r," reset_n=",(int)level(PIN_RESET_N));
 field(r," host_wake=",(int)host_wake());
}
/* MR2 bit 7: the transmitter feeds the receiver inside the UART. Shows that the
 * UART and its clock work before the chip is involved; the time that 32 bytes
 * take is the real baud rate. */
static unsigned loopback(unsigned *us){
 uint8_t bytes[32];unsigned same=0;
 for(unsigned i=0;i<32;i++)bytes[i]=(uint8_t)(0x55U^(i*7U));
 wr(0,U_MR2,0xb4);rx_flush();
 uint64_t start=now();
 wr(0,U_NCF_TX,32);wr(0,U_CR,CR_CLEAR_TX_READY);
 for(unsigned i=0;i<32;i+=4){
  uint32_t word=(uint32_t)bytes[i]|((uint32_t)bytes[i+1]<<8)|((uint32_t)bytes[i+2]<<16)|((uint32_t)bytes[i+3]<<24);
  if(!wait_sr(SR_TXRDY))break;
  wr(0,U_TF,word);
 }
 for(unsigned n=0;n<10000U&&!(rd(0,U_SR)&SR_TXEMT);n++){uart_poll();IODelay(10);}
 *us=(unsigned)((now()-start)/1000ULL);
 for(unsigned n=0;n<100U&&rxHave<32U;n++){uart_poll();IODelay(100);}
 for(unsigned i=0;i<32&&i<rxHave;i++)if(rxRaw[i]==bytes[i])same++;
 wr(0,U_MR2,0x34);wr(0,U_CR,CR_RESET_RX);wr(0,U_CR,CR_RESET_ERR);wr(0,U_CR,CR_RX_EN);rx_arm();rxHave=0;
 return same;
}
static int version(const char *when){
 static const uint8_t readVersion[4]={0x01,0x01,0x10,0x00};
 int answer=hci(readVersion,4,1000);Report r=line(when);verdict(&r,answer);
 if(!answer&&btEventLen>=15){
  field(&r," hci=",btEvent[7]);put(&r," rev=");hex(&r,(uint32_t)btEvent[8]|((uint32_t)btEvent[9]<<8),4);field(&r," lmp=",btEvent[10]);
  field(&r," manufacturer=",(int)((uint32_t)btEvent[11]|((uint32_t)btEvent[12]<<8)));
  put(&r," lmp_subversion=");hex(&r,(uint32_t)btEvent[13]|((uint32_t)btEvent[14]<<8),4);
  put(&r,btEvent[13]==0x17&&btEvent[14]==0x42?" (BCM4329B1)":" (not 4217: BlueTool has no firmware for it)");
 }
 say(&r);
 return answer?answer:btEventLen>=15?0:2;
}
/* Same order as brcm_patchram_plus.c: Download Minidriver, 50 ms, every record
 * of the .hcd as a command with its answer awaited, then (caller) HCI Reset. */
static int patch_download(void){
 static const uint8_t minidriver[4]={0x01,0x2e,0xfc,0x00};
 unsigned total=0,done=0;uint64_t start=now();
 for(unsigned at=0;at+3U<=LEO_BT_PATCH_BYTES;at+=3U+leo_bt_patch[at+2])total++;
 int answer=hci(minidriver,4,1000);
 if(answer){Report r=line("bt 7 patch: minidriver");verdict(&r,answer);say(&r);return answer;}
 IOSleep(50);
 for(unsigned at=0;at+3U<=LEO_BT_PATCH_BYTES;){
  unsigned size=3U+leo_bt_patch[at+2];
  if(at+size>LEO_BT_PATCH_BYTES){answer=2;break;}
  btCommand[0]=0x01;for(unsigned i=0;i<size;i++)btCommand[1+i]=leo_bt_patch[at+i];
  answer=hci(btCommand,1U+size,1000);if(answer)break;
  at+=size;done++;
  if(now()-start>30000000000ULL){answer=1;break;}
 }
 Report r=line("bt 7 patch:");field(&r," ",(int)done);field(&r," of ",(int)total);field(&r," records, ",(int)LEO_BT_PATCH_BYTES);
 field(&r," bytes, ",(int)((now()-start)/1000000ULL));put(&r," ms");verdict(&r,answer);say(&r);
 return answer;
}
static int hci_reset(const char *when,unsigned tries){
 static const uint8_t reset[4]={0x01,0x03,0x0c,0x00};int answer=1;unsigned n=0;
 while(n<tries&&answer==1){n++;answer=hci(reset,4,1000);}
 Report r=line(when);verdict(&r,answer);field(&r," tries=",(int)n);say(&r);
 return answer;
}
static void show_name(const uint8_t *name,Report *r){
 char text[41];unsigned n=0;
 while(n<40U&&name[n]>=0x20&&name[n]<0x7f){text[n]=(char)name[n];n++;}
 text[n]=0;put(r," \"");put(r,text);put(r,"\"");
}
/* General inquiry, 8 x 1.28 s, then the names of up to four audio devices.
 * Prints only the end of each address. */
static int scan(void){
 static const uint8_t rssiMode[5]={0x01,0x45,0x0c,0x01,0x01},inquiry[9]={0x01,0x01,0x04,0x05,0x33,0x8b,0x9e,0x08,0x00};
 static struct{uint8_t address[6],repetition,clock[2],audio;}found[16];unsigned count=0,junk=0,ended=0;
 (void)hci(rssiMode,5,1000);                /* an error only means results without RSSI */
 int answer=hci(inquiry,9,1000);
 {Report r=line("bt 11 search");verdict(&r,answer);say(&r);}
 if(answer)return answer;
 uint64_t start=now();
 while(!ended&&now()-start<14000000000ULL){
  unsigned length=rx_event(btEvent,sizeof(btEvent),1000,&junk);
  if(!length)continue;
  uint8_t code=btEvent[1];
  if(code==0x01){ended=1;break;}
  if(code!=0x02&&code!=0x22)continue;
  unsigned number=btEvent[3],after=4U+number*(code==0x02?9U:8U); /* address 6, repetition 1, reserved 2 or 1 */
  if(!number||length<4U+number*14U)continue;
  for(unsigned i=0;i<number;i++){
   const uint8_t *address=btEvent+4U+6U*i,*cod=btEvent+after+3U*i,*clock=btEvent+after+3U*number+2U*i;unsigned k=0;
   for(;k<count;k++){unsigned same=0;while(same<6U&&found[k].address[same]==address[same])same++;if(same==6U)break;}
   if(k<count||count==16U)continue;
   for(unsigned b=0;b<6U;b++)found[count].address[b]=address[b];
   found[count].repetition=btEvent[4U+6U*number+i];found[count].clock[0]=clock[0];found[count].clock[1]=clock[1];
   found[count].audio=(cod[1]&0x1fU)==0x04U;count++;
   Report r=line("bt 11 device ..:");hex(&r,address[1],2);put(&r,":");hex(&r,address[0],2);
   put(&r," class=");hex(&r,((uint32_t)cod[2]<<16)|((uint32_t)cod[1]<<8)|cod[0],6);
   if(code==0x22)field(&r," rssi=",(int)(int8_t)btEvent[after+5U*number+i]);
   if((cod[1]&0x1fU)==0x04U)put(&r," AUDIO");
   say(&r);
  }
 }
 if(!ended){static const uint8_t cancel[4]={0x01,0x02,0x04,0x00};(void)hci(cancel,4,1000);}
 for(unsigned k=0,asked=0;k<count&&asked<4U;k++){
  if(!found[k].audio)continue;
  asked++;
  uint8_t request[14]={0x01,0x19,0x04,0x0a};
  for(unsigned b=0;b<6U;b++)request[4+b]=found[k].address[b];
  request[10]=found[k].repetition;request[11]=0;request[12]=found[k].clock[0];request[13]=(uint8_t)(found[k].clock[1]|0x80U);
  Report r=line("bt 11 name ..:");hex(&r,found[k].address[1],2);put(&r,":");hex(&r,found[k].address[0],2);
  int asking=hci(request,14,1000);
  if(!asking){
   uint64_t begin=now();bool got=false;
   while(!got&&now()-begin<8000000000ULL){
    unsigned length=rx_event(btEvent,sizeof(btEvent),1000,&junk);
    if(length>=12U&&btEvent[1]==0x07){got=true;if(btEvent[3]){put(&r," status ");hex(&r,btEvent[3],2);}else show_name(btEvent+10,&r);}
   }
   if(!got)put(&r," no answer");
  }else verdict(&r,asking);
  say(&r);
 }
 Report r=line("bt 11 search done, devices=");dec(&r,(int)count);if(!ended)put(&r," (no end event)");say(&r);
 return ended?0:1;
}

extern "C" int ios6leo_bt_test(BtEmit emit,unsigned mode){
 if(!emit)return -1;
 if(!OSCompareAndSwap(0,1,&btBusy)){emit("bt: port in use (test running, or the Bluetooth driver has it open)\n");return -1;}
 btEmit=emit;
 int result=0,answer=0,enabled=0,rated=0,refused=0;uint32_t status=0;bool clock=false,touched=false;unsigned us=0,same=0;
 if(!map_hw()){Report r=line("bt 1 register mapping FAILED");say(&r);result=-2;goto done;}
 if(!ios6leo_proc_comm_init()){Report r=line("bt 1 modem mailbox NOT READY");say(&r);result=-3;goto done;}
 {Report r=line("bt 1 pins before:");line_levels(&r);say(&r);}

 touched=true;chip_power(0);                      /* held in reset while the pins are set up */
 refused=pins_config(&status);
 {
  static const uint8_t number[8]={PIN_RTS,PIN_CTS,PIN_RX,PIN_TX,PIN_RESET_N,PIN_SHUTDOWN_N,PIN_CHIP_WAKE,PIN_HOST_WAKE};
  Report r=line("bt 2 pin setup:");
  if(!refused)put(&r," ok");
  else{put(&r," refused for GPIO");for(unsigned i=0;i<8;i++)if((refused>>i)&1)field(&r," ",number[i]);field(&r,", status ",(int)status);put(&r,", going on like Linux");}
  say(&r);
 }

 clock=clock_on(2,&enabled,&rated);
 {
  uint32_t a=AMSS_UART1DM_CLK,b=0;int khz=ios6leo_proc_comm(PCOM_CLK_KHZ,&a,&b,&status);
  Report r=line("bt 3 uart clock:");field(&r," enable=",enabled);field(&r," speed=",rated);field(&r," gate=",clock_gate());
  if(!khz)field(&r," kHz=",(int)a);
  if(!clock)put(&r," CLOSED, stop");
  say(&r);
 }
 if(!clock){clock_off();result=-5;goto done;}
 uart_init();rxOverruns=0;rxHave=0;
 {
  uint64_t t=now();for(unsigned i=0;i<10;i++)IOSleep(1);
  unsigned nap=(unsigned)((now()-t)/10000ULL);
  same=loopback(&us);
  Report r=line("bt 4 uart loopback:");field(&r," ",(int)same);put(&r," of 32 bytes");
  if(us){field(&r,", ",(int)us);field(&r," us = ",(int)(320000000U/us));put(&r," baud (want about 115200)");}
  field(&r,", 1 ms sleep = ",(int)nap);put(&r," us");say(&r);     /* no verdict: the chip decides */
 }

 for(unsigned way=0;way<2;way++){
  /* 0: rfkill order, reset released, then the regulator on.
   * 1: regulator on, then a 100 ms reset pulse, as Apple's boot script does. */
  chip_power(0);IOSleep(50);
  if(!way)chip_power(1);
  else{pin(PIN_CHIP_WAKE,1);pin(PIN_RESET_N,0);pin(PIN_SHUTDOWN_N,1);IOSleep(100);pin(PIN_RESET_N,1);}
  IOSleep(200);
  Report r=line(way?"bt 5 chip on (second way):":"bt 5 chip on:");line_levels(&r);say(&r);
  answer=hci_reset("bt 6 hci reset:",way?3:2);
  if(answer!=1)break;
 }
 if(answer){result=answer==3?-6:answer==1?-7:-8;goto done;}
 if(version("bt 6 version:")){result=-9;goto done;}
 {
  static const uint8_t readAddress[4]={0x01,0x09,0x10,0x00};
  answer=hci(readAddress,4,1000);Report r=line("bt 6 address:");verdict(&r,answer);
  if(!answer&&btEventLen>=13){put(&r," ");for(unsigned i=12;i>=10;i--){hex(&r,btEvent[i],2);put(&r,":");}put(&r,"..:..:..");}
  say(&r);                                          /* factory default 43:29:b1 until the host writes one */
 }

 if(!(mode&1U)&&LEO_BT_PATCH_BYTES){
  answer=patch_download();if(answer){result=-11;goto done;}
  IOSleep(200);
  if(hci_reset("bt 8 hci reset after patch:",3)||version("bt 8 version:")){result=-12;goto done;}
 }else{Report r=line("bt 7 patch: skipped");say(&r);}
 {
  static const uint8_t readName[4]={0x01,0x14,0x0c,0x00};
  answer=hci(readName,4,1000);Report r=line("bt 9 name:");verdict(&r,answer);
  if(!answer&&btEventLen>=20)show_name(btEvent+7,&r);
  say(&r);
 }
 {
  /* The rate BTServer uses (transport-speed 921600): Update Baud Rate, answer
   * at the old rate, then clock index 4 (14.7456 MHz) and CSR 0xff. */
  static const uint8_t fast[10]={0x01,0x18,0xfc,0x06,0x00,0x00,0x00,0x10,0x0e,0x00},readName[4]={0x01,0x14,0x0c,0x00};unsigned good=0;
  answer=hci(fast,10,1000);
  if(!answer){
   int r=pcom(PCOM_CLK_SPEED,AMSS_UART1DM_CLK,4,&status);
   if(r)IOLog("leo-bt: UART1DM clock speed 4 refused r=%d status=%u\n",r,(unsigned)status);
   wr(0,U_CSR,0xff);wr(0,U_MR1,48U|0x80U);IOSleep(20);     /* receiver holds the chip off when its FIFO fills */
   for(unsigned i=0;i<5U;i++){answer=hci(readName,4,500);if(!answer)good++;}
  }
  Report r=line("bt 10 921600 baud:");field(&r," ",(int)good);put(&r," of 5 answers");if(good<5U)verdict(&r,answer);say(&r);
  if(good<5U){result=-13;goto done;}
 }
 if((mode&2U)&&scan())result=-14;
done:
 if(btReg[0]&&btReg[1]){
  if(touched)chip_power(0);
  if(clock){
   /* Chip off, inside the UART only: how much the transmitter takes in one go.
    * Decides how often the driver must feed it. Last, as it leaves the FIFO full. */
   unsigned words=0;uart_init();wr(0,U_MR2,0xb4);wr(0,U_NCF_TX,2048);wr(0,U_CR,CR_CLEAR_TX_READY);
   while(words<512U&&(rd(0,U_SR)&SR_TXRDY)){wr(0,U_TF,0x55555555U);words++;}
   Report r=line("bt transmit fifo:");field(&r," ",(int)(words*4U));put(&r," bytes");say(&r);
   uart_off();clock_off();
  }
 }
 {Report r=line("bt off, overruns=");dec(&r,(int)rxOverruns);say(&r);}
 IOLog("leo-bt: chip test result=%d\n",result);
 OSCompareAndSwap(1,0,&btBusy);
 return result;
}

/* ======================================================================
 * The driver proper. Registered only by ios6leo_register_bluetooth() and only
 * with boot-arg leo_bt=1.
 *
 * What user space gets (names and numbers read out of the iOS 6.1.6 BTServer
 * and BlueTool binaries of this root file system):
 *  - IOService "bluetooth", also attached in the IODeviceTree plane, with
 *    "local-mac-address" (6 bytes) and "transport-speed" (4 bytes LE). BTServer
 *    exits without the address; BlueTool "device -D -S" takes its baud from
 *    transport-speed (2400000 when the property is missing).
 *  - /dev/cu.bluetooth and /dev/uart.bluetooth: one BSD tty (line discipline,
 *    termios, select/kqueue). BTServer access()es cu.bluetooth first, then
 *    uart.bluetooth; it uses tcgetattr/cfsetspeed/cfmakeraw/tcsetattr and
 *    ioctl 0x80045402 (IOSSIOSPEED, _IOW('T',2,speed_t)).
 *  - kernel control "com.apple.uart.bluetooth", SOCK_STREAM: the data path of
 *    BlueTool and of BTServer (its "POSIX" driver; cu.bluetooth is only
 *    access()ed). BTServer takes "transport-encoding" for the framing, 3 = H4BC
 *    (H4, Broadcom sleep over btwake) when the property is missing. Opened
 *    with (socket(PF_SYSTEM,SOCK_STREAM,SYSPROTO_CONTROL), ioctl
 *    CTLIOCGINFO, connect with sc_unit 0). Its only two socket options, level
 *    SYSPROTO_CONTROL (2): getsockopt 0x402c7413 (the TIOCGETA number) reads
 *    a 44-byte struct termios, setsockopt 0x802c7414 (TIOCSETA) writes one
 *    (BlueTool: cfmakeraw, cfsetspeed, c_iflag|=IGNPAR, c_cflag=0x38b00 =
 *    CS8|CREAD|CLOCAL|CCTS_OFLOW|CRTS_IFLOW). It reads byte by byte, select()s
 *    for readability and skips any byte that is not 02/03/04 between packets.
 *  - /dev/btwake, /dev/btreset, /dev/btpoweroff: BlueTool holds them open.
 *    Open btwake = BT_CHIP_WAKE high; open btreset = BT_RESET_N low; open
 *    btpoweroff = BT_SHUTDOWN_N low ("power on" closes it). "pulse" is open,
 *    usleep, close.
 *
 * Design: no interrupt and no data mover. One worker thread owns UART1DM and
 * polls it (1 ms while bytes move, 10 ms when the open port is quiet, blocked
 * when nobody has the port open). Both directions go through 16 KB software
 * rings; the hardware holds the chip off with automatic RFR when the receive
 * FIFO fills, so nothing is lost while a poll is late.
 *   - Received bytes go to the kernel control client when one is connected,
 *     else to the tty, else they are dropped.
 *   - A speed change takes effect after every byte written before it has
 *     left the transmitter.
 *   - The chip is powered from the first open of a port until btpoweroff is
 *     opened; it stays powered across close so that BlueTool can load the
 *     patch and disconnect before BTServer opens the tty.
 *   - After power-on or a reset release nothing is sent for 150 ms.
 *   - BT_CHIP_WAKE is also raised by the driver for 3 s around every
 *     transmission, so a chip in sleep mode is awake before bytes reach it.
 * Lock order: tty lock or none, then btLock. The worker never holds btLock
 * while it calls into the tty or the socket layer.
 * ====================================================================== */
enum{BT_RING=16384,BT_CHUNK=256,BT_TTY_FEED_LIMIT=400,BT_BOOT_MS=150,BT_WAKE_MS=3000};
enum{MR1_RFR_LEVEL=48,MR1_CTS_CTL=0x40,MR1_RX_RDY_CTL=0x80}; /* msm_serial_hs.c: fifosize 64 - 16 */
#define BT_SOPT_GETA   0x402c7413U   /* BlueTool getsockopt name */
#define BT_SOPT_SETA   0x802c7414U   /* BlueTool setsockopt name */
#define BT_IOSSDATALAT 0x80045400UL  /* _IOW('T',0,unsigned long) */
#define BT_IOSSPREEMPT 0x80045401UL  /* _IOW('T',1,int) */
#define BT_IOSSIOSPEED 0x80045402UL  /* _IOW('T',2,speed_t) */
typedef char bt_termios_is_44_bytes[sizeof(struct termios)==44?1:-1];

struct BtRing{uint32_t head,tail;uint8_t data[BT_RING];};
static IOLock *btLock;
static BtRing *btRx,*btTx;                 /* btRx: worker only. btTx: under btLock */
static struct tty *btTty;static int btTtyMajor=-1,btNodeMajor=-1;
static kern_ctl_ref btCtl;static struct termios btCtlTermios;
static uint32_t btCtlUnit,btTtyOpens;
static bool btReady,btUp,btKick,btCtlOpen,btChipWanted,btOffOpen,btResetOpen,btWakeOpen,btPower,btResetN,btWakePin;
static bool btWantPending,btFrameReset,btTtyKick;
static uint32_t btWantBaud=115200,btWantCflag,btWantSeq,btBaud,btCflag,btClock;
static uint64_t btTxHold,btWakeUntil,btLastRx;
static uint8_t btChunk[BT_CHUNK];static unsigned btChunkLen,btChunkPos;
static uint8_t frType,frBuf[4];static unsigned frHdr,frGot,frBody;
static uint32_t btStatRx,btStatTx,btStatDrop,btStatOverrun,btStatTrim;

static void bt_kick_locked(void){btKick=true;IOLockWakeup(btLock,&btKick,true);}
/* UART1DM clock speed index (clock-wince.c table) and CSR for a baud rate.
 * Up to 460800 the clock is 7.3728 MHz and CSR divides; above, CSR is 0xff
 * (divide by 16) and the clock is 16 x baud, so only rates with an exact
 * clock exist. */
static bool bt_speed(uint32_t baud,uint32_t *clock,uint32_t *csr,uint32_t *stale){
 static const struct{uint32_t baud;uint8_t clock,csr,stale;}table[]={
  {300,2,0x00,1},{600,2,0x11,1},{1200,2,0x22,1},{2400,2,0x33,1},{4800,2,0x44,1},{9600,2,0x55,2},{14400,2,0x66,3},
  {19200,2,0x77,4},{28800,2,0x88,6},{38400,2,0x99,8},{57600,2,0xaa,16},{76800,2,0xbb,16},{115200,2,0xcc,31},
  {230400,2,0xee,31},{460800,2,0xff,31},{921600,4,0xff,31},{1000000,6,0xff,31},{1500000,7,0xff,31},
  {2000000,8,0xff,31},{2500000,9,0xff,31},{3000000,10,0xff,31},{3200000,11,0xff,31},{3500000,12,0xff,31},
  {3686400,13,0xff,31},{4000000,15,0xff,31}};
 for(unsigned i=0;i<sizeof(table)/sizeof(table[0]);i++)if(table[i].baud==baud){
  if(clock)*clock=table[i].clock;if(csr)*csr=table[i].csr;if(stale)*stale=table[i].stale;return true;
 }
 return false;
}
/* Ask the worker for a line setting. baud 0 keeps the rate. */
static int bt_request(uint32_t baud,uint32_t cflag){
 if(baud&&!bt_speed(baud,0,0,0))return EINVAL;
 IOLockLock(btLock);
 if(baud)btWantBaud=baud;
 btWantCflag=cflag&(CCTS_OFLOW|CRTS_IFLOW);btWantSeq=btTx->head;btWantPending=true;bt_kick_locked();
 IOLockUnlock(btLock);
 return 0;
}
static unsigned bt_tx_space(void){IOLockLock(btLock);unsigned space=BT_RING-(btTx->head-btTx->tail);IOLockUnlock(btLock);return space;}
static unsigned bt_tx_put(const uint8_t *bytes,unsigned count){
 IOLockLock(btLock);
 unsigned space=BT_RING-(btTx->head-btTx->tail);if(count>space)count=space;
 for(unsigned i=0;i<count;i++)btTx->data[(btTx->head+i)&(BT_RING-1U)]=bytes[i];
 btTx->head+=count;if(count)bt_kick_locked();
 IOLockUnlock(btLock);
 return count;
}
/* Pins from state; btLock held. GPIO writes are short masked updates. */
static void bt_pins_locked(void){
 if(!btReady)return;
 bool power=btChipWanted&&!btOffOpen,resetN=power&&!btResetOpen;uint64_t t=now();
 if(power&&!btPower){
  pin(PIN_CHIP_WAKE,1);btWakePin=true;btWakeUntil=t+BT_WAKE_MS*1000000ULL;
  pin(PIN_RESET_N,resetN);pin(PIN_SHUTDOWN_N,1);btTxHold=t+BT_BOOT_MS*1000000ULL;btFrameReset=true;
 }else if(!power&&btPower){
  pin(PIN_SHUTDOWN_N,0);pin(PIN_RESET_N,0);pin(PIN_CHIP_WAKE,0);btWakePin=false;
 }else if(power&&resetN!=btResetN){
  pin(PIN_RESET_N,resetN);if(resetN){btTxHold=t+BT_BOOT_MS*1000000ULL;btFrameReset=true;}
 }
 btPower=power;btResetN=resetN;
 if(power){bool wake=btWakeOpen||t<btWakeUntil;if(wake!=btWakePin){pin(PIN_CHIP_WAKE,wake);btWakePin=wake;}}
}

/* ---- H4 framing, used only to recognise padding ---- */
static bool fr_boundary(void){return !frHdr&&!frBody;}
static void fr_feed(uint8_t b){
 if(fr_boundary()){frType=b;frGot=0;frHdr=b==2?4U:b==3?3U:b==4?2U:0U;return;}
 if(frHdr){
  frBuf[frGot++]=b;
  if(--frHdr==0)frBody=frType==4?frBuf[1]:frType==2?((unsigned)frBuf[2]|((unsigned)frBuf[3]<<8)):frBuf[2];
 }else frBody--;
}
static unsigned rx_space(void){return BT_RING-(btRx->head-btRx->tail);}
static void rx_push(uint8_t b){btRx->data[btRx->head&(BT_RING-1U)]=b;btRx->head++;fr_feed(b);btStatRx++;}

/* ---- worker side: hardware <-> rings ---- */
static bool bt_apply(uint32_t baud,uint32_t cflag){
 uint32_t clock=2,csr=0xcc,stale=31,status=0;
 if(!bt_speed(baud,&clock,&csr,&stale))return false;
 if(clock!=btClock){                         /* the modem's answer is only logged, as in Linux */
  int r=pcom(PCOM_CLK_SPEED,AMSS_UART1DM_CLK,clock,&status);
  if(r)IOLog("leo-bt: UART1DM clock speed %u refused r=%d status=%u\n",(unsigned)clock,r,(unsigned)status);
  btClock=clock;
 }
 wr(0,U_CSR,csr);wr(0,U_IPR,(stale&0x1fU)|((stale<<2)&0xffffff80U));
 wr(0,U_MR1,MR1_RFR_LEVEL|MR1_RX_RDY_CTL|((cflag&CCTS_OFLOW)?MR1_CTS_CTL:0U));
 btBaud=baud;btCflag=cflag;btFrameReset=true;
 return true;
}
static bool bt_hw_up(uint32_t baud,uint32_t cflag){
 int enabled=0,rated=0;
 if(!OSCompareAndSwap(0,1,&btBusy))return false;           /* the self-test has the port */
 btClock=0;
 if(!clock_on(2,&enabled,&rated)){clock_off();OSCompareAndSwap(1,0,&btBusy);return false;}
 btClock=2;uart_init();
 if(!bt_apply(baud,cflag))(void)bt_apply(115200,cflag);
 btRx->head=btRx->tail=0;btChunkLen=btChunkPos=0;frHdr=frBody=0;btLastRx=now();
 IOLockLock(btLock);
 btPower=false;                              /* the self-test may have switched the chip off behind us */
 btUp=true;bt_pins_locked();
 IOLockUnlock(btLock);
 return true;
}
static void bt_hw_down(void){
 IOLockLock(btLock);
 if(btTtyOpens||btCtlOpen){IOLockUnlock(btLock);return;}   /* opened again meanwhile */
 btUp=false;btTx->head=btTx->tail=0;btWantSeq=0;
 IOLockUnlock(btLock);
 uart_off();clock_off();
 btChunkLen=btChunkPos=0;btRx->head=btRx->tail=0;
 OSCompareAndSwap(1,0,&btBusy);
}
/* Receiver FIFO into the ring. Whole words are four real bytes. A transfer
 * that ended with a stale event has RX_TOTAL_SNAP real bytes in total, the
 * last word may be partial (msm_serial_hsl handle_rx_dm does the same sum).
 * The QEMU model has no stale event in programmed I/O and pads the last word
 * of a burst with zeroes: zero bytes that follow a complete H4 packet in the
 * word that emptied the FIFO are taken as that padding and dropped (a real
 * packet never starts with 00). */
static bool bt_rx(void){
 bool moved=false;uint32_t sr=rd(0,U_SR);
 if(sr&SR_OVERRUN){wr(0,U_CR,CR_RESET_ERR);btStatOverrun++;}
 if(btFrameReset){btFrameReset=false;frHdr=frBody=0;}
 bool stale=(rd(0,U_ISR)&ISR_RXSTALE)!=0;uint32_t snap=stale?rd(0,U_SNAP):0;
 if(stale&&snap){
  uint32_t left=snap>rxTaken?snap-rxTaken:0;
  while(left&&rx_space()>=4&&(rd(0,U_SR)&SR_RXRDY)){
   uint32_t word=rd(0,U_RF),valid=left<4?left:4;
   for(uint32_t k=0;k<valid;k++)rx_push((uint8_t)(word>>(8U*k)));
   rxTaken+=valid;left-=valid;moved=true;
  }
  if(!left||!(rd(0,U_SR)&SR_RXRDY))rx_arm();   /* else the ring is full: finish this transfer next time */
 }else{
  unsigned lastKept=4;
  for(unsigned guard=0;guard<1024U&&rx_space()>=4&&(sr&SR_RXRDY);guard++){
   uint32_t word=rd(0,U_RF);sr=rd(0,U_SR);rxTaken+=4;moved=true;lastKept=4;
   for(unsigned k=0;k<4;k++){
    if(!(sr&SR_RXRDY)&&fr_boundary()&&(word>>(8U*k))==0){lastKept=k;btStatTrim+=4U-k;break;}
    rx_push((uint8_t)(word>>(8U*k)));
   }
  }
  /* A stale event that fired while the loop ran: the last word was partial. */
  if(moved&&!stale&&(rd(0,U_ISR)&ISR_RXSTALE)){
   stale=true;snap=rd(0,U_SNAP);
   if(snap&&rxTaken>snap){
    uint32_t extra=rxTaken-snap,dropped=4U-lastKept;
    extra=extra>dropped?extra-dropped:0;if(extra>lastKept)extra=lastKept;
    btRx->head-=extra;btStatRx-=extra;frHdr=frBody=0;
   }
  }
  if(stale)rx_arm();
 }
 if(moved)btLastRx=now();
 else if(!fr_boundary()&&now()-btLastRx>500000000ULL)frHdr=frBody=0;
 return moved;
}
/* Ring to the client. */
static bool bt_deliver(void){
 uint32_t count=btRx->head-btRx->tail;if(!count)return false;
 uint32_t at=btRx->tail&(BT_RING-1U),run=BT_RING-at;if(run>count)run=count;if(run>2048U)run=2048U;
 IOLockLock(btLock);bool ctl=btCtlOpen;uint32_t unit=btCtlUnit,ttys=btTtyOpens;IOLockUnlock(btLock);
 if(ctl&&btCtl){
  size_t space=0;
  if(ctl_getenqueuespace(btCtl,unit,&space)||!space)return false;
  if(run>space)run=(uint32_t)space;
  if(ctl_enqueuedata(btCtl,unit,btRx->data+at,run,0))return false;
  btRx->tail+=run;return true;
 }
 if(ttys){
  struct tty *tp=btTty;uint32_t done=0;
  tty_lock(tp);
  if(tp->t_state&TS_ISOPEN){
   while(done<count&&done<1024U&&tp->t_rawq.c_cc+tp->t_canq.c_cc<BT_TTY_FEED_LIMIT){
    (void)(*linesw[tp->t_line].l_rint)(btRx->data[(btRx->tail+done)&(BT_RING-1U)],tp);done++;
   }
  }else done=count;
  tty_unlock(tp);
  btRx->tail+=done;return done!=0;
 }
 btStatDrop+=count;btRx->tail=btRx->head;return true;
}
/* Ring to the transmitter: one NCF_TX transfer of up to BT_CHUNK bytes at a
 * time, words pushed while the FIFO takes them, never waiting. */
static bool bt_tx(void){
 if(!btChunkLen){
  bool waiting=false;uint64_t t=now();
  IOLockLock(btLock);
  uint32_t count=btTx->head-btTx->tail;
  if(btWantPending){uint32_t limit=btWantSeq-btTx->tail;if(limit>BT_RING)limit=0;if(count>limit)count=limit;}
  if(count&&btPower&&btResetN){
   waiting=true;
   if(!btWakePin){btWakeUntil=t+BT_WAKE_MS*1000000ULL;bt_pins_locked();if(btTxHold<t+5000000ULL)btTxHold=t+5000000ULL;}
   else if(t>=btTxHold&&(rd(0,U_SR)&SR_TXEMT)){
    if(count>BT_CHUNK)count=BT_CHUNK;
    for(uint32_t i=0;i<count;i++)btChunk[i]=btTx->data[(btTx->tail+i)&(BT_RING-1U)];
    btTx->tail+=count;btChunkLen=count;btChunkPos=0;btWakeUntil=t+BT_WAKE_MS*1000000ULL;btTtyKick=btTtyOpens!=0;
   }
  }
  IOLockUnlock(btLock);
  if(!btChunkLen)return waiting;
  wr(0,U_NCF_TX,btChunkLen);wr(0,U_CR,CR_CLEAR_TX_READY);
 }
 while(btChunkPos<btChunkLen&&(rd(0,U_SR)&SR_TXRDY)){
  uint32_t word=0;for(unsigned k=0;k<4&&btChunkPos+k<btChunkLen;k++)word|=(uint32_t)btChunk[btChunkPos+k]<<(8U*k);
  wr(0,U_TF,word);btChunkPos+=4;
 }
 if(btChunkPos>=btChunkLen){btStatTx+=btChunkLen;btChunkLen=btChunkPos=0;}
 return true;
}
static void bt_tty_start(struct tty *tp);
static bool bt_bsd_register(void);
static void bt_sleep(unsigned ms){
 AbsoluteTime deadline;clock_interval_to_deadline(ms,kMillisecondScale,&deadline);
 IOLockLock(btLock);
 if(!btKick)(void)IOLockSleepDeadline(btLock,&btKick,deadline,THREAD_UNINT);
 btKick=false;
 IOLockUnlock(btLock);
}
static void bt_worker(void *,wait_result_t){
 unsigned tries=0,idle=0;uint32_t status=0;bool warned=false,ok;
 /* tty, devfs and kernel controls exist only once BSD is up; IOBSD is
  * published from bsd_init after tty_init, vfsinit and domaininit and before
  * devfs is mounted. */
 (void)IOService::waitForService(IOService::resourceMatching("IOBSD"));
 ok=bt_bsd_register();
 while(ok&&!(ok=map_hw()&&ios6leo_proc_comm_init())&&++tries<300U){ok=true;IOSleep(100);}
 if(ok){chip_power(0);(void)pins_config(&status);}
 if(!ok){
  IOLog("leo-bt: devices, UART1DM or proc_comm not usable (status %08x), Bluetooth stays off\n",(unsigned)status);
  IOLockLock(btLock);for(;;)(void)IOLockSleep(btLock,&btReady,THREAD_UNINT);
 }
 IOLockLock(btLock);btReady=true;bt_pins_locked();IOLockUnlock(btLock);
 for(;;){
  IOLockLock(btLock);
  bool want=btTtyOpens||btCtlOpen;
  if(!want&&!btUp){btKick=false;(void)IOLockSleep(btLock,&btKick,THREAD_UNINT);IOLockUnlock(btLock);continue;}
  uint32_t baud=btWantBaud,cflag=btWantCflag;bool pending=btWantPending&&btWantSeq==btTx->tail;
  bt_pins_locked();
  IOLockUnlock(btLock);
  if(want&&!btUp){
   if(!bt_hw_up(baud,cflag)){
    if(!warned){warned=true;IOLog("leo-bt: UART1DM busy or its clock refused, retrying\n");}
    bt_sleep(500);
   }
   idle=0;continue;
  }
  if(!want){bt_hw_down();continue;}
  if(pending&&!btChunkLen&&(rd(0,U_SR)&SR_TXEMT)){
   if(!bt_apply(baud,cflag))IOLog("leo-bt: %u baud refused\n",(unsigned)baud);
   IOLockLock(btLock);if(btWantBaud==baud&&btWantCflag==cflag)btWantPending=false;IOLockUnlock(btLock);
  }
  bool moved=bt_rx();moved|=bt_deliver();moved|=bt_tx();
  if(btTtyKick){struct tty *tp=btTty;btTtyKick=false;tty_lock(tp);if(tp->t_state&TS_ISOPEN)bt_tty_start(tp);tty_unlock(tp);}
  if(moved)idle=0;else if(idle<1000U)idle++;
  bt_sleep(idle<200U?1U:10U);
 }
}

/* ---- /dev/cu.bluetooth, /dev/uart.bluetooth ---- */
/* t_oproc: tty lock held. Output queue into the transmit ring. */
static void bt_tty_start(struct tty *tp){
 uint8_t bytes[256];
 if(!(tp->t_state&(TS_TIMEOUT|TS_TTSTOP))){
  while(tp->t_outq.c_cc>0){
   unsigned space=bt_tx_space();int cc=ndqb(&tp->t_outq,0);
   if(!space||cc<=0)break;
   if(cc>(int)sizeof(bytes))cc=(int)sizeof(bytes);if((unsigned)cc>space)cc=(int)space;
   (void)q_to_b(&tp->t_outq,bytes,cc);(void)bt_tx_put(bytes,(unsigned)cc);
  }
 }
 if(tp->t_outq.c_cc>0)tp->t_state|=TS_BUSY;else tp->t_state&=~TS_BUSY;
 (*linesw[tp->t_line].l_start)(tp);
}
/* t_param: tty lock held. A rate this UART cannot make exactly keeps the
 * current one (BTServer sets the real rate with IOSSIOSPEED afterwards);
 * c_ospeed 0 is "hang up" and changes nothing either. */
static int bt_tty_param(struct tty *tp,struct termios *t){
 if(bt_request((uint32_t)t->c_ospeed,(uint32_t)t->c_cflag))(void)bt_request(0,(uint32_t)t->c_cflag);
 tp->t_ispeed=t->c_ispeed;tp->t_ospeed=t->c_ospeed;tp->t_cflag=t->c_cflag;
 return 0;
}
static int bt_tty_open(dev_t dev,int,int,struct proc *p){
 unsigned unit=minor(dev);struct tty *tp=btTty;int error;
 if(unit>1U)return ENXIO;
 tty_lock(tp);
 tp->t_oproc=bt_tty_start;tp->t_param=bt_tty_param;tp->t_dev=dev;
 if(!(tp->t_state&TS_ISOPEN)){
  IOLockLock(btLock);uint32_t baud=btWantBaud;IOLockUnlock(btLock);
  tp->t_iflag=0;tp->t_oflag=0;tp->t_lflag=0;tp->t_cflag=CREAD|CS8|CLOCAL;
  tp->t_ispeed=tp->t_ospeed=baud;termioschars(&tp->t_termios);tp->t_cc[VMIN]=1;tp->t_cc[VTIME]=0;ttsetwater(tp);
 }else if((tp->t_state&TS_XCLUDE)&&proc_suser(p)){tty_unlock(tp);return EBUSY;}
 tp->t_state|=TS_CARR_ON;
 error=(*linesw[tp->t_line].l_open)(dev,tp);
 tty_unlock(tp);
 if(!error){IOLockLock(btLock);btTtyOpens|=1U<<unit;btChipWanted=true;bt_kick_locked();IOLockUnlock(btLock);}
 return error;
}
static int bt_tty_close(dev_t dev,int flag,int,struct proc *){
 unsigned unit=minor(dev);struct tty *tp=btTty;int error=0;
 if(unit>1U)return ENXIO;
 IOLockLock(btLock);bool last=!(btTtyOpens&~(1U<<unit));IOLockUnlock(btLock);
 if(last){
  tty_lock(tp);
  if(!bt_tx_space())ttyflush(tp,FWRITE);            /* nothing is moving: do not wait for it */
  error=(*linesw[tp->t_line].l_close)(tp,flag);(void)ttyclose(tp);
  tty_unlock(tp);
 }
 IOLockLock(btLock);btTtyOpens&=~(1U<<unit);bt_kick_locked();IOLockUnlock(btLock);
 return error;
}
static int bt_tty_read(dev_t,struct uio *uio,int ioflag){
 struct tty *tp=btTty;tty_lock(tp);int error=(*linesw[tp->t_line].l_read)(tp,uio,ioflag);tty_unlock(tp);return error;
}
static int bt_tty_write(dev_t,struct uio *uio,int ioflag){
 struct tty *tp=btTty;tty_lock(tp);int error=(*linesw[tp->t_line].l_write)(tp,uio,ioflag);tty_unlock(tp);return error;
}
static int bt_tty_select(dev_t,int which,void *wql,struct proc *p){
 struct tty *tp=btTty;tty_lock(tp);int result=ttyselect(tp,which,wql,p);tty_unlock(tp);return result;
}
static int bt_tty_stop(struct tty *,int){return 0;}
static int bt_tty_ioctl(dev_t,u_long cmd,caddr_t data,int flag,struct proc *p){
 struct tty *tp=btTty;int error=0;
 tty_lock(tp);
 switch(cmd){
 case BT_IOSSIOSPEED:{
  uint32_t baud=(uint32_t)*(speed_t *)data;
  error=baud?bt_request(baud,(uint32_t)tp->t_cflag):EINVAL;
  if(!error)tp->t_ispeed=tp->t_ospeed=baud;
  break;}
 case BT_IOSSDATALAT:case BT_IOSSPREEMPT:break;
 case TIOCMGET:*(int *)data=TIOCM_LE|TIOCM_DTR|TIOCM_RTS|TIOCM_CTS|TIOCM_CAR|TIOCM_DSR;break;
 case TIOCMSET:case TIOCMBIS:case TIOCMBIC:case TIOCSDTR:case TIOCCDTR:case TIOCSBRK:case TIOCCBRK:break;
 default:
  error=(*linesw[tp->t_line].l_ioctl)(tp,cmd,data,flag,p);
  if(error==ENOTTY)error=ttioctl_locked(tp,cmd,data,flag,p);
  break;
 }
 tty_unlock(tp);
 return error;
}

/* ---- /dev/btwake, /dev/btreset, /dev/btpoweroff ---- */
static void bt_node(unsigned which,bool open){
 IOLockLock(btLock);
 if(which==0)btWakeOpen=open;else if(which==1)btResetOpen=open;else btOffOpen=open;
 bt_pins_locked();bt_kick_locked();
 IOLockUnlock(btLock);
}
static int bt_node_open(dev_t dev,int,int,struct proc *){if(minor(dev)>2)return ENXIO;bt_node(minor(dev),true);return 0;}
static int bt_node_close(dev_t dev,int,int,struct proc *){if(minor(dev)>2)return ENXIO;bt_node(minor(dev),false);return 0;}

/* ---- kernel control com.apple.uart.bluetooth ---- */
static errno_t bt_ctl_connect(kern_ctl_ref,struct sockaddr_ctl *address,void **unitinfo){
 IOLockLock(btLock);
 if(btCtlOpen){IOLockUnlock(btLock);return EBUSY;}
 bzero(&btCtlTermios,sizeof(btCtlTermios));
 btCtlTermios.c_cflag=CS8|CREAD|CLOCAL|btWantCflag;btCtlTermios.c_ispeed=btCtlTermios.c_ospeed=btWantBaud;
 btCtlTermios.c_cc[VMIN]=1;
 btCtlUnit=address->sc_unit;btCtlOpen=true;btChipWanted=true;bt_kick_locked();
 IOLockUnlock(btLock);
 *unitinfo=0;
 return 0;
}
static errno_t bt_ctl_disconnect(kern_ctl_ref,u_int32_t,void *){
 IOLockLock(btLock);btCtlOpen=false;bt_kick_locked();IOLockUnlock(btLock);
 return 0;
}
static errno_t bt_ctl_send(kern_ctl_ref,u_int32_t,void *,mbuf_t packet,int){
 errno_t error=0;
 for(mbuf_t m=packet;m&&!error;m=mbuf_next(m)){
  const uint8_t *bytes=(const uint8_t *)mbuf_data(m);size_t left=mbuf_len(m);unsigned waited=0;
  while(left){
   unsigned done=bt_tx_put(bytes,(unsigned)left);bytes+=done;left-=done;
   if(left){if(++waited>2000U){error=ENOBUFS;break;}IOSleep(1);}   /* the socket is not locked here */
  }
 }
 mbuf_freem(packet);
 return error;
}
static errno_t bt_ctl_getopt(kern_ctl_ref,u_int32_t,void *,int opt,void *data,size_t *len){
 if((uint32_t)opt!=BT_SOPT_GETA)return ENOPROTOOPT;
 if(data){
  if(*len<sizeof(struct termios))return EINVAL;
  IOLockLock(btLock);bcopy(&btCtlTermios,data,sizeof(struct termios));IOLockUnlock(btLock);
 }
 *len=sizeof(struct termios);
 return 0;
}
static errno_t bt_ctl_setopt(kern_ctl_ref,u_int32_t,void *,int opt,void *data,size_t len){
 if((uint32_t)opt!=BT_SOPT_SETA)return ENOPROTOOPT;
 if(!data||len<sizeof(struct termios))return EINVAL;
 const struct termios *t=(const struct termios *)data;
 int error=bt_request((uint32_t)t->c_ospeed,(uint32_t)t->c_cflag);
 if(error){IOLog("leo-bt: BlueTool asked for %u baud, not available\n",(unsigned)t->c_ospeed);return error;}
 IOLockLock(btLock);bcopy(data,&btCtlTermios,sizeof(struct termios));IOLockUnlock(btLock);
 return 0;
}

static struct cdevsw btTtySwitch={bt_tty_open,bt_tty_close,bt_tty_read,bt_tty_write,bt_tty_ioctl,bt_tty_stop,eno_reset,0,
 bt_tty_select,eno_mmap,eno_strat,0,0,D_TTY};
static struct cdevsw btNodeSwitch={bt_node_open,bt_node_close,eno_rdwrt,eno_rdwrt,eno_ioctl,eno_stop,eno_reset,0,
 eno_select,eno_mmap,eno_strat,0,0,0};

/* BSD side, from the worker once BSD is up. */
static bool bt_bsd_register(void){
 btTty=ttymalloc();if(!btTty)return false;
 btTtyMajor=cdevsw_add(-1,&btTtySwitch);btNodeMajor=cdevsw_add(-1,&btNodeSwitch);
 if(btTtyMajor<0||btNodeMajor<0){IOLog("leo-bt: no character device slot\n");return false;}
 (void)cdevsw_setkqueueok(btTtyMajor,&btTtySwitch,0);
 btTty->t_dev=makedev(btTtyMajor,0);
 if(!devfs_make_node(makedev(btTtyMajor,0),DEVFS_CHAR,UID_ROOT,GID_WHEEL,0666,"cu.bluetooth"))return false;
 (void)devfs_make_node(makedev(btTtyMajor,1),DEVFS_CHAR,UID_ROOT,GID_WHEEL,0666,"uart.bluetooth");
 (void)devfs_make_node(makedev(btNodeMajor,0),DEVFS_CHAR,UID_ROOT,GID_WHEEL,0666,"btwake");
 (void)devfs_make_node(makedev(btNodeMajor,1),DEVFS_CHAR,UID_ROOT,GID_WHEEL,0666,"btreset");
 (void)devfs_make_node(makedev(btNodeMajor,2),DEVFS_CHAR,UID_ROOT,GID_WHEEL,0666,"btpoweroff");
 struct kern_ctl_reg control;bzero(&control,sizeof(control));
 strlcpy(control.ctl_name,"com.apple.uart.bluetooth",sizeof(control.ctl_name));
 control.ctl_flags=CTL_FLAG_REG_SOCK_STREAM;control.ctl_sendsize=8192;control.ctl_recvsize=32768;
 control.ctl_connect=bt_ctl_connect;control.ctl_disconnect=bt_ctl_disconnect;control.ctl_send=bt_ctl_send;
 control.ctl_setopt=bt_ctl_setopt;control.ctl_getopt=bt_ctl_getopt;
 if(ctl_register(&control,&btCtl)){IOLog("leo-bt: kernel control not registered\n");btCtl=0;}
 return true;
}

static bool bt_parse_address(const char *text,uint8_t *address){
 for(unsigned i=0;i<6;i++){
  unsigned value=0;
  for(unsigned k=0;k<2;k++){
   char c=*text++;unsigned digit=c>='0'&&c<='9'?(unsigned)(c-'0'):c>='a'&&c<='f'?(unsigned)(c-'a'+10):c>='A'&&c<='F'?(unsigned)(c-'A'+10):16U;
   if(digit>15U)return false;
   value=value*16U+digit;
  }
  address[i]=(uint8_t)value;
  if(i<5&&*text++!=':')return false;
 }
 return *text==0&&(address[0]|address[1]|address[2]|address[3]|address[4]|address[5])!=0;
}
/* One line of state for the debug monitor. */
extern "C" void ios6leo_bt_status(char *out,unsigned cap){
 if(!out||cap<2)return;
 Report r={out,cap,0};out[0]=0;
 if(!btLock){put(&r,"bt: driver not registered (leo_bt=1 enables)\n");return;}
 field(&r,"bt: ready=",btReady);field(&r," up=",btUp);field(&r," tty=",(int)btTtyOpens);field(&r," ctl=",btCtlOpen);
 field(&r," power=",btPower);field(&r," reset_n=",btResetN);field(&r," wake=",btWakePin);field(&r," baud=",(int)btBaud);
 put(&r," flow=");hex(&r,btCflag>>16,1);field(&r," rx=",(int)btStatRx);field(&r," tx=",(int)btStatTx);
 field(&r," dropped=",(int)btStatDrop);field(&r," overruns=",(int)btStatOverrun);field(&r," pad=",(int)btStatTrim);
 if(btReady){field(&r," host_wake=",(int)host_wake());}
 put(&r,"\n");
}

extern const IORegistryPlane *gIODTPlane;
extern "C" void ios6leo_register_bluetooth(IOService *platform){
 /* Default address: locally administered (02), then the HTC OUI tail and the
  * serial part of the address the emulator's BCM4329 model uses
  * (00:23:76:48:44:33). The phone's own address is in NAND (block 505, page
  * 6), which this port cannot read: pass it with leo_bt_addr=xx:xx:xx:xx:xx:xx. */
 uint8_t address[6]={0x02,0x23,0x76,0x48,0x44,0x33};
 char text[32];int enabled=0;uint32_t speed=921600;thread_t thread;
 (void)PE_parse_boot_argn("leo_bt",&enabled,sizeof(enabled));
 if(!enabled||btLock||!platform)return;
 text[0]=0;
 if(PE_parse_boot_argn("leo_bt_addr",text,sizeof(text))){
  uint8_t parsed[6];text[sizeof(text)-1]=0;
  if(bt_parse_address(text,parsed))bcopy(parsed,address,6);
  else IOLog("leo-bt: leo_bt_addr must be xx:xx:xx:xx:xx:xx, using the default\n");
 }
 (void)PE_parse_boot_argn("leo_bt_speed",&speed,sizeof(speed));
 if(!bt_speed(speed,0,0,0))speed=921600;
 btRx=(BtRing *)IOMalloc(sizeof(BtRing));btTx=(BtRing *)IOMalloc(sizeof(BtRing));btLock=IOLockAlloc();
 if(!btRx||!btTx||!btLock){IOLog("leo-bt: no memory\n");return;}
 btRx->head=btRx->tail=0;btTx->head=btTx->tail=0;

 IOService *nub=new IOService;
 if(nub&&nub->init()){
  IORegistryEntry *root=IORegistryEntry::fromPath("/",gIODTPlane);
  uint8_t rate[4]={(uint8_t)speed,(uint8_t)(speed>>8),(uint8_t)(speed>>16),(uint8_t)(speed>>24)};
  nub->setName("bluetooth");
  nub->setProperty("name",(void *)"bluetooth",10);nub->setProperty("device_type",(void *)"bluetooth",10);
  nub->setProperty("compatible",(void *)"bluetooth,bcm4329",18);
  nub->setProperty("local-mac-address",address,6);nub->setProperty("transport-speed",rate,4);
  if(nub->attach(platform)){
   if(root)(void)nub->attachToParent(root,gIODTPlane);
   nub->registerService();
  }
  if(root)root->release();
 }
 /* 81 = BASEPRI_KERNEL like the USB serial poll: short work every millisecond that must not
  * wait behind a busy app, or music on a Bluetooth speaker breaks up. */
 if(kernel_thread_start_priority(bt_worker,0,81,&thread)==KERN_SUCCESS)thread_deallocate(thread);
 else IOLog("leo-bt: no worker thread\n");
 IOLog("leo-bt: registered, %02x:%02x:%02x:%02x:%02x:%02x, transport %u baud\n",address[0],address[1],address[2],address[3],
  address[4],address[5],(unsigned)speed);
}
#endif
