#if defined(BOARD_CONFIG_QSD8250_LEO)
/*
 * HTC HD2 (QSD8250) Adreno 200 bring-up test for the iOS 6 kernel.
 *
 * Does nothing at boot. It needs the boot argument leo_gpu=1, and then acts
 * only when the serial command "gpu" is typed: power the graphics rail and
 * clocks, read the chip ID, load the command processor microcode, start the
 * ring, fill a 64x64 off-screen buffer, check every pixel, power down.
 *
 * Rules:
 *   - Every wait has a limit. No interrupt is enabled; everything is polled.
 *   - Rail and clocks only through the modem (proc_comm), GPU ids only. The
 *     shared clock controller is read for the log and never written, so the
 *     MDP/PPP clock, the AXI reset and the row reset are not touched.
 *   - One private buffer, kept for the whole boot. The GPU MMU is off, so GPU
 *     addresses are physical and every address given to it is in that buffer.
 *   - If the GPU will not go idle its clocks and rail stay on (cutting power
 *     during a bus transfer could stop the bus) and it is not used again.
 *
 * Own code. Hardware facts: register names and the order of the first steps
 * from the published HD2 Linux driver (reference only, no code taken), packet
 * and shader encodings from Mesa freedreno a2xx (MIT, Copyright (c) 2012-2018
 * Rob Clark, Jonathan Marek).
 */
#include <IOKit/IOLib.h>
#include <IOKit/IOMemoryDescriptor.h>
#include <IOKit/IOBufferMemoryDescriptor.h>
#include <pexpert/pexpert.h>
#include <mach/vm_param.h>
#include <machine/machine_routines.h>
#include "IOS6LeoProcComm.h"
#include "IOS6LeoGPUMicrocode.inc"

extern "C" int ios6leo_gpu_run(int stage,int keepRail);
extern "C" void ios6leo_gpu_status(uint32_t out[4]);

enum { GPU_PHYS=0xA0000000U, GPU_BYTES=0x20000U, CLKCTL_PHYS=0xA8600000U };
enum { PCOM_CLK_ENABLE=50, PCOM_CLK_DISABLE=51, PCOM_CLK_IS_ON=52,
       PCOM_RAIL_DISABLE=95, PCOM_RAIL_ENABLE=96, PCOM_RAIL_CONTROL=97 };
enum { CLK_IMEM=55, CLK_GRP=56, RAIL_GRP=0 };

/* registers, dword index */
enum {
 R_PATCH=0x001, R_RBBM_CNTL=0x03b, R_SOFT_RESET=0x03c,
 R_MMU_CONFIG=0x040, R_MPU_BASE=0x046, R_MPU_END=0x047,
 R_PFP_ADDR=0x0c0, R_PFP_DATA=0x0c1,
 R_RB_BASE=0x1c0, R_RB_CNTL=0x1c1, R_RB_RPTR_ADDR=0x1c3, R_RB_RPTR=0x1c4,
 R_RB_WPTR=0x1c5, R_RB_WPTR_DELAY=0x1c6, R_RB_WPTR_BASE=0x1c8,
 R_QUEUE_THRESHOLDS=0x1d5, R_SCRATCH_UMSK=0x1dc, R_SCRATCH_ADDR=0x1dd,
 R_CP_INT_CNTL=0x1f2, R_CP_INT_STATUS=0x1f3, R_CP_INT_ACK=0x1f4,
 R_ME_CNTL=0x1f6, R_ME_STATUS=0x1f7, R_ME_RAM_WADDR=0x1f8, R_ME_RAM_DATA=0x1fa,
 R_CP_DEBUG=0x1fc, R_RBBM_DEBUG=0x39b, R_PM_OVERRIDE1=0x39c, R_PM_OVERRIDE2=0x39d,
 R_RBBM_INT_CNTL=0x3b4, R_PERIPHID1=0x3f9, R_PERIPHID2=0x3fa, R_CP_STAT=0x47f,
 R_RBBM_STATUS=0x5d0, R_MH_ARBITER=0xa40, R_MH_INT_MASK=0xa42,
 R_MH_INT_STATUS=0xa43, R_MH_AXI_ERROR=0xa45,
 R_SQ_INST_STORE=0xd02, R_SQ_INT_CNTL=0xd34, R_TC_CNTL_STATUS=0xe00,
 R_TP0_CHICKEN=0xe1e, R_RB_BC_CONTROL=0xf01, R_RB_EDRAM_INFO=0xf02,
 /* context registers, set with SET_CONSTANT */
 C_SURFACE_INFO=0x2000, C_COLOR_INFO=0x2001, C_DEPTH_INFO=0x2002,
 C_SCREEN_SCISSOR=0x200e, C_WINDOW_OFFSET=0x2080, C_WINDOW_SCISSOR=0x2081,
 C_MAX_VTX=0x2100, C_INDX_OFFSET=0x2102, C_COLOR_MASK=0x2104, C_BLEND_RED=0x2105,
 C_VPORT=0x210f, C_PROGRAM_CNTL=0x2180, C_CONTEXT_MISC=0x2181,
 C_INTERPOLATOR=0x2182, C_WRAPPING=0x2183, C_PS_PROGRAM=0x21f6, C_VS_PROGRAM=0x21f7,
 C_DEPTHCONTROL=0x2200, C_BLEND_CONTROL=0x2201, C_COLORCONTROL=0x2202,
 C_CLIP_CNTL=0x2204, C_SC_MODE=0x2205, C_VTE_CNTL=0x2206, C_MODECONTROL=0x2208,
 C_SAMPLE_POS=0x220a, C_POINT_SIZE=0x2280, C_VIZ_QUERY=0x2293, C_LINE_CNTL=0x2300,
 C_AA_CONFIG=0x2301, C_VTX_CNTL=0x2302, C_VS_CONST=0x2307, C_PS_CONST=0x2308,
 C_AA_MASK=0x2312, C_VERTEX_REUSE=0x2316, C_OUT_DEALLOC=0x2317, C_COPY_CONTROL=0x2318,
 C_COPY_OFFSET=0x231c, C_COLOR_DEST_MASK=0x2326, C_POLY_OFFSET=0x2380
};
/* PM4 type 3 opcodes */
enum { OP_DRAW_INDX=0x22, OP_WAIT_IDLE=0x26, OP_IM_LOAD_IMM=0x2b, OP_SET_CONSTANT=0x2d,
       OP_INVALIDATE=0x3b, OP_MEM_WRITE=0x3d, OP_EVENT_WRITE=0x46, OP_ME_INIT=0x48,
       OP_SHADER_BASES=0x4a, OP_DRAW_INIT_FLAGS=0x4b, OP_WAIT_REG_EQ=0x52,
       OP_PROTECTED_MODE=0x5f };

enum { IDLE_STATUS=0x110, MH_BUSY_BITS=0x000c0000 };
/* layout of the private buffer */
enum { BLOCK=0x20000, RING_DW=4096, OFF_RPTR=0x4000, OFF_WPTR=0x4040, OFF_SCRATCH=0x4080,
       OFF_FENCE=0x4100, OFF_VERTS=0x5000, OFF_GUARD0=0xf000, OFF_DEST=0x10000,
       DEST_W=64, DEST_H=64, DEST_BYTES=DEST_W*DEST_H*4, OFF_GUARD1=OFF_DEST+DEST_BYTES,
       GUARD_BYTES=0x1000 };
static const uint32_t PATTERN=0xa5a5a5a5U;
/* 64/255, 128/255, 1, 192/255: four different bytes, so a swap shows */
static const uint32_t fillColor[4]={0x3e808081U,0x3f008081U,0x3f800000U,0x3f40c0c1U};
static const uint32_t FILL_PIXEL=0xc0ff8040U;

/* Vertex shader: fetch the position with fetch constant 26, export it.
 * Pixel shader: export constant 0. */
static const uint32_t vsCode[]={
 0x00031003,0x00001000,0xc2000000,  /* EXEC @3 (sync, fetch); ALLOC position */
 0x00021004,0x00001000,0xc4000000,  /* EXEC @4 (sync); ALLOC parameters */
 0x00000005,0x00002000,0x00000000,  /* EXEC_END; NOP */
 0x19a81000,0x00392a88,0x0000000c,  /* VTX_FETCH R1.xyz1 = 32_32_32_FLOAT[R0.x], 12 byte stride */
 0x140f803e,0x00000000,0xe2010100   /* MAXv export62 = R1, R1 */
};
static const uint32_t psCode[]={
 0x00000000,0x1001c400,0x20000002,  /* ALLOC colour; EXEC_END @1 (sync) */
 0x140f8000,0x00000000,0x22000000   /* MAXv export0 = C0, C0 */
};
static const uint32_t vertices[9]={ /* corners of the rectangle, clip space */
 0xbf800000,0x3f800000,0, 0x3f800000,0x3f800000,0, 0xbf800000,0xbf800000,0
};

static IOMemoryDescriptor *gpuDesc,*clkDesc;static IOMemoryMap *gpuMap,*clkMap;
static volatile uint32_t *gpu,*clk;
static IOBufferMemoryDescriptor *block;static uint8_t *blockVA;static uint32_t blockPA;
static volatile uint32_t *ring;static uint32_t wptr;static bool overflow;
static bool quarantined;static uint32_t lastStep,lastChip,lastStatus;static int lastResult=-100;

static inline void barrier(void){__asm__ __volatile__("dsb sy":::"memory");}
static uint32_t rd(uint32_t reg){barrier();uint32_t v=gpu[reg];barrier();return v;}
static void wr(uint32_t reg,uint32_t v){barrier();gpu[reg]=v;barrier();}
/* The step is on the console before the hardware is touched, so after a hang
 * the last line names the access that did it. */
static void step(uint32_t n,const char *text){lastStep=n;IOLog("IOS6LEO GPU step %u: %s\n",n,text);IOSleep(30);}

static int pcom(uint32_t cmd,uint32_t a,uint32_t b,uint32_t *answer)
{
 uint32_t status=0;int r=ios6leo_proc_comm(cmd,&a,&b,&status);
 if(answer)*answer=a;
 if(r)IOLog("IOS6LEO GPU modem command %u refused result=%d status=%u\n",(unsigned)cmd,r,(unsigned)status);
 return r;
}
static void log_clocks(const char *when)
{
 IOLog("IOS6LEO GPU clocks %s: glbl=%08x grp-md=%08x grp-ns=%08x axi-reset=%08x row-reset=%08x grp-gfs=%08x clamp=%08x\n",when,
  (unsigned)clk[0],(unsigned)clk[0x80/4],(unsigned)clk[0x84/4],(unsigned)clk[0x208/4],(unsigned)clk[0x214/4],
  (unsigned)clk[0x284/4],(unsigned)clk[0x290/4]);
}
static bool prepare(void)
{
 if(!ios6leo_proc_comm_init())return false;
 if(!gpu){
  if(!gpuDesc)gpuDesc=IOMemoryDescriptor::withPhysicalAddress(GPU_PHYS,GPU_BYTES,kIODirectionInOut);
  if(gpuDesc&&!gpuMap)gpuMap=gpuDesc->map(kIOMapInhibitCache);
  if(!gpuMap)return false;
  gpu=(volatile uint32_t *)gpuMap->getAddress();
 }
 if(!clk){
  if(!clkDesc)clkDesc=IOMemoryDescriptor::withPhysicalAddress(CLKCTL_PHYS,4096,kIODirectionInOut);
  if(clkDesc&&!clkMap)clkMap=clkDesc->map(kIOMapInhibitCache|kIOMapReadOnly);
  if(!clkMap)return false;
  clk=(volatile uint32_t *)clkMap->getAddress();
 }
 if(!block){
  IOBufferMemoryDescriptor *m=IOBufferMemoryDescriptor::withOptions(
   kIODirectionInOut|kIOMemoryPhysicallyContiguous|kIOMemoryMapperNone|kIOMapInhibitCache,BLOCK,4096);
  if(!m)return false;
  IOByteCount length=0;uint64_t pa=m->getPhysicalSegment(0,&length,kIOMemoryMapperNone);
  uint8_t *va=(uint8_t *)m->getBytesNoCopy();uint32_t covered=(uint32_t)length;
  bool ok=va&&length&&length<=BLOCK&&!(pa&4095U)&&pa>=0x12000000ULL&&pa<=0x2e700000ULL-BLOCK;
  while(ok&&covered<BLOCK){
   IOByteCount more=0;uint64_t next=m->getPhysicalSegment(covered,&more,kIOMemoryMapperNone);
   if(!more||more>BLOCK-covered||next!=pa+covered)ok=false;else covered+=(uint32_t)more;
  }
  if(!ok){IOLog("IOS6LEO GPU buffer rejected pa=%llx\n",(unsigned long long)pa);m->release();return false;}
  flush_dcache((vm_offset_t)va,BLOCK,0);
  block=m;blockVA=va;blockPA=(uint32_t)pa;
 }
 return gpu&&clk&&block;
}

/* ---- command stream ---- */
static void out(uint32_t v){if(wptr>=RING_DW-1U){overflow=true;return;}ring[wptr++]=v;}
static void pkt0(uint32_t reg,uint32_t v){out(reg);out(v);}
static void pkt3(uint32_t op,uint32_t count){out(0xc0000000U|((count-1U)<<16)|(op<<8));}
static void ctx(uint32_t reg,uint32_t v){pkt3(OP_SET_CONSTANT,2);out(0x40000U|(reg-0x2000U));out(v);}
static void ctx_run(uint32_t reg,const uint32_t *v,uint32_t n)
{pkt3(OP_SET_CONSTANT,n+1U);out(0x40000U|(reg-0x2000U));for(uint32_t i=0;i<n;i++)out(v[i]);}
static void wait_idle_packet(void){pkt3(OP_WAIT_IDLE,1);out(0);}
static void shader(uint32_t type,const uint32_t *code,uint32_t n)
{pkt3(OP_IM_LOAD_IMM,n+2U);out(type);out(n);for(uint32_t i=0;i<n;i++)out(code[i]);}
static void draw_rect(void)
{
 pkt3(OP_WAIT_REG_EQ,4);out(R_RBBM_STATUS);out(0);out(0x1000);out(1);
 pkt3(OP_DRAW_INDX,2);out(0);out((3U<<16)|(2U<<6)|8U); /* 3 vertices, automatic index, rectangle */
 wait_idle_packet();
}
static void dump(const char *why)
{
 lastStatus=rd(R_RBBM_STATUS);
 IOLog("IOS6LEO GPU %s: rbbm=%08x rptr=%u wptr=%u cp-stat=%08x cp-int=%08x me=%08x mh-int=%08x axi-err=%08x\n",why,
  (unsigned)lastStatus,(unsigned)rd(R_RB_RPTR),(unsigned)wptr,(unsigned)rd(R_CP_STAT),(unsigned)rd(R_CP_INT_STATUS),
  (unsigned)rd(R_ME_STATUS),(unsigned)rd(R_MH_INT_STATUS),(unsigned)rd(R_MH_AXI_ERROR));
}
/* Give the ring to the GPU, wait until it has read it all and is idle. */
static bool submit(const char *what)
{
 if(overflow){IOLog("IOS6LEO GPU ring overflow, not submitted\n");return false;}
 wr(R_RB_WPTR,wptr);
 for(unsigned ms=0;ms<500U;ms++){
  if(rd(R_RB_RPTR)==wptr&&rd(R_RBBM_STATUS)==IDLE_STATUS){
   lastStatus=IDLE_STATUS;IOLog("IOS6LEO GPU %s done in about %u ms, %u ring words\n",what,ms,(unsigned)wptr);return true;}
  if(ms==100U)wr(R_RB_WPTR,wptr); /* a lost doorbell costs one repeat */
  IOSleep(1);
 }
 dump(what);return false;
}
static bool wait_fence(uint32_t offset,uint32_t value)
{
 volatile uint32_t *f=(volatile uint32_t *)(blockVA+offset);
 for(unsigned ms=0;ms<100U;ms++){barrier();if(*f==value)return true;IOSleep(1);}
 IOLog("IOS6LEO GPU fence at +%x holds %08x, expected %08x\n",(unsigned)offset,(unsigned)*f,(unsigned)value);
 return false;
}

/* ---- steps ---- */
static int power_on(void)
{
 uint32_t was=0;
 (void)pcom(PCOM_CLK_IS_ON,CLK_GRP,0,&was);
 IOLog("IOS6LEO GPU graphics clock before: %u\n",(unsigned)was);log_clocks("before");
 /* manual rail mode first, or switching the clock would switch the rail */
 if(pcom(PCOM_RAIL_CONTROL,RAIL_GRP,1,0)||pcom(PCOM_RAIL_ENABLE,RAIL_GRP,0,0))return -10;
 IOSleep(20);
 if(pcom(PCOM_CLK_ENABLE,CLK_GRP,0,0))return -11;
 if(pcom(PCOM_CLK_ENABLE,CLK_IMEM,0,0)){(void)pcom(PCOM_CLK_DISABLE,CLK_GRP,0,0);return -12;}
 IOSleep(10);log_clocks("after");
 uint32_t on=0;
 /* reading the GPU without a clock would hang the bus: ask before reading */
 if(pcom(PCOM_CLK_IS_ON,CLK_GRP,0,&on)||!on||(clk[0x290/4]&4U)){
  IOLog("IOS6LEO GPU clock not confirmed (on=%u), registers not touched\n",(unsigned)on);
  (void)pcom(PCOM_CLK_DISABLE,CLK_IMEM,0,0);(void)pcom(PCOM_CLK_DISABLE,CLK_GRP,0,0);return -13;
 }
 return 0;
}
static int identify(void)
{
 uint32_t a=rd(R_PERIPHID1),b=rd(R_PERIPHID2),p=rd(R_PATCH);
 lastStatus=rd(R_RBBM_STATUS);lastChip=((a&0xffU)<<16)|((b&0xffU)<<8)|(p&0xffU);
 IOLog("IOS6LEO GPU id: periph1=%08x periph2=%08x patch=%08x rbbm=%08x\n",(unsigned)a,(unsigned)b,(unsigned)p,(unsigned)lastStatus);
 if((a==0xffffffffU&&b==0xffffffffU)||(!a&&!b&&!p&&!lastStatus))return -20;
 return 0;
}
static int reset_core(void)
{
 wr(R_MH_ARBITER,0x07c86590);          /* all five bus clients, page limit 16 */
 wr(R_MPU_BASE,0);wr(R_MPU_END,0xfffff000);
 wr(R_MMU_CONFIG,0);
 wr(R_PM_OVERRIDE1,0xfffffffe);wr(R_PM_OVERRIDE2,0xffffffff);
 wr(R_SOFT_RESET,0xffffffff);IOSleep(30);wr(R_SOFT_RESET,0);IOSleep(1);
 /* the reset may clear them, and the MMU must be off before any fetch */
 wr(R_MMU_CONFIG,0);wr(R_MPU_BASE,0);wr(R_MPU_END,0xfffff000);wr(R_MH_ARBITER,0x07c86590);
 wr(R_RBBM_CNTL,0x4442);
 wr(C_VS_PROGRAM,0);wr(C_PS_PROGRAM,0);
 wr(R_PM_OVERRIDE1,0);wr(R_PM_OVERRIDE2,0);
 wr(R_RBBM_DEBUG,0x00080000);
 wr(R_RBBM_INT_CNTL,0);wr(R_CP_INT_CNTL,0);wr(R_SQ_INT_CNTL,0);wr(R_MH_INT_MASK,0);
 wr(R_RB_EDRAM_INFO,4);                /* 256 KiB at address 0 */
 if(rd(R_MMU_CONFIG)!=0||rd(R_RB_EDRAM_INFO)!=4U){
  IOLog("IOS6LEO GPU registers do not hold their values: mmu=%08x edram=%08x\n",(unsigned)rd(R_MMU_CONFIG),(unsigned)rd(R_RB_EDRAM_INFO));
  return -30;
 }
 return 0;
}
static int start_ring(void)
{
 volatile uint32_t *w=(volatile uint32_t *)blockVA;
 for(uint32_t i=0;i<BLOCK/4U;i++)w[i]=i<RING_DW?0x80000000U:0; /* ring = type 2 no-operations */
 for(unsigned i=0;i<9U;i++)w[OFF_VERTS/4+i]=vertices[i];
 for(uint32_t i=OFF_GUARD0/4;i<(OFF_GUARD1+GUARD_BYTES)/4;i++)w[i]=PATTERN;
 ring=w;wptr=0;overflow=false;barrier();
 wr(R_ME_CNTL,0x10000000);             /* halted while it is set up */
 wr(R_RB_WPTR_BASE,blockPA+OFF_WPTR);wr(R_RB_WPTR_DELAY,0);
 /* 4096 words = 2^11 quadwords, block 2^9; no pointer polling, no swap */
 wr(R_RB_CNTL,(rd(R_RB_CNTL)&~0x88133f3fU)|(9U<<8)|11U);
 wr(R_RB_BASE,blockPA);wr(R_RB_RPTR_ADDR,blockPA+OFF_RPTR);
 wr(R_CP_INT_ACK,0xffffffff);
 wr(R_SCRATCH_ADDR,blockPA+OFF_SCRATCH);wr(R_SCRATCH_UMSK,0);
 wr(R_CP_DEBUG,0x02000000);
 wr(R_ME_RAM_WADDR,0);for(uint32_t i=1;i<sizeof(leo_yamato_pm4)/4U;i++)wr(R_ME_RAM_DATA,leo_yamato_pm4[i]);
 wr(R_PFP_ADDR,0);for(uint32_t i=1;i<sizeof(leo_yamato_pfp)/4U;i++)wr(R_PFP_DATA,leo_yamato_pfp[i]);
 IOLog("IOS6LEO GPU microcode loaded: pm4 %u words, pfp %u words\n",(unsigned)(sizeof(leo_yamato_pm4)/4U-1U),(unsigned)(sizeof(leo_yamato_pfp)/4U-1U));
 wr(R_QUEUE_THRESHOLDS,0x000c0804);
 wr(R_ME_CNTL,0);
 /* first packet: which registers belong to a context, where shaders start */
 pkt3(OP_ME_INIT,18);
 out(0x3ff);out(0);out(0);
 out(C_SURFACE_INFO-0x2000);out(C_WINDOW_OFFSET-0x2000);out(C_MAX_VTX-0x2000);out(C_PROGRAM_CNTL-0x2000);
 out(C_DEPTHCONTROL-0x2000);out(C_POINT_SIZE-0x2000);out(C_LINE_CNTL-0x2000);out(C_POLY_OFFSET-0x2000);
 out(0x80000180);out(1);out(0);out(0);out(0x200001f2);out(0);out(0);
 if(!submit("ring start"))return -40;
 pkt3(OP_PROTECTED_MODE,1);out(0);
 pkt3(OP_MEM_WRITE,2);out(blockPA+OFF_FENCE);out(0x4c454f31);
 if(!submit("memory write"))return -41;
 return wait_fence(OFF_FENCE,0x4c454f31)?0:-42;
}
static int fill(void)
{
 /* state that never changes afterwards */
 pkt0(R_RB_BC_CONTROL,0x1c004046);
 ctx(C_VIZ_QUERY,0x20);ctx(C_VERTEX_REUSE,2);ctx(C_OUT_DEALLOC,2);
 pkt0(R_TP0_CHICKEN,2);
 pkt3(OP_INVALIDATE,1);out(0x7fff);
 ctx(C_VS_CONST,0x00100020);ctx(C_PS_CONST,0x000e0120);
 static const uint32_t vtxRange[2]={0xffffffff,0};ctx_run(C_MAX_VTX,vtxRange,2);
 ctx(C_INDX_OFFSET,0);ctx(C_INTERPOLATOR,0xffffffff);
 ctx(C_AA_CONFIG,0);ctx(C_LINE_CNTL,0);ctx(C_WINDOW_OFFSET,0);
 ctx(C_SAMPLE_POS,0x88888888);ctx(C_COLOR_DEST_MASK,0xffffffff);
 static const uint32_t zero2[2]={0,0};ctx_run(C_WRAPPING,zero2,2);
 pkt3(OP_DRAW_INIT_FLAGS,1);out(0);
 pkt3(OP_WAIT_REG_EQ,4);out(R_RBBM_STATUS);out(0);out(0x5f601000);out(1);
 pkt0(R_SQ_INST_STORE,0x180);
 pkt3(OP_INVALIDATE,1);out(0x300);
 pkt3(OP_SHADER_BASES,1);out(0x80000180);
 static const uint32_t blend[4]={0,0,0,0xff};ctx_run(C_BLEND_RED,blend,4);
 ctx(C_COLOR_MASK,0xf);ctx(C_VTE_CNTL,0x43f);
 static const uint32_t vtx[5]={1,0x3f800000,0x3f800000,0x3f800000,0x3f800000};ctx_run(C_VTX_CNTL,vtx,5);
 /* target: 64x64 RGBA8888 at the start of the GPU's own memory */
 static const uint32_t surface[3]={DEST_W,5,0};ctx_run(C_SURFACE_INFO,surface,3);
 static const uint32_t scissor[2]={0,((uint32_t)DEST_H<<16)|DEST_W};
 ctx_run(C_SCREEN_SCISSOR,scissor,2);ctx_run(C_WINDOW_SCISSOR,scissor,2);
 static const uint32_t view[6]={0x42000000,0x42000000,0x42000000,0x42000000,0,0};ctx_run(C_VPORT,view,6);
 /* rectangle and shaders */
 pkt3(OP_SET_CONSTANT,3);out(0x1009c);out((blockPA+OFF_VERTS)|3U);out(36);
 shader(0,vsCode,sizeof(vsCode)/4U);shader(1,psCode,sizeof(psCode)/4U);
 ctx(C_CONTEXT_MISC,6);ctx(C_PROGRAM_CNTL,0x10038001);
 pkt0(R_TC_CNTL_STATUS,1);
 pkt3(OP_SET_CONSTANT,5);out(0x480);for(unsigned i=0;i<4U;i++)out(fillColor[i]);
 ctx(C_DEPTHCONTROL,0);ctx(C_COLORCONTROL,0xc27);ctx(C_BLEND_CONTROL,0);
 ctx(C_CLIP_CNTL,0);ctx(C_SC_MODE,0x80240);ctx(C_AA_MASK,0xffff);
 ctx(C_MODECONTROL,4);
 draw_rect();
 if(!submit("fill"))return -50;
 /* copy the tile to memory */
 ctx(C_DEPTHCONTROL,8);ctx(C_COPY_OFFSET,0);ctx(C_MODECONTROL,6);
 const uint32_t copy[4]={0,blockPA+OFF_DEST,DEST_W/32,0x3c058};ctx_run(C_COPY_CONTROL,copy,4);
 draw_rect();
 ctx(C_MODECONTROL,4);
 pkt3(OP_EVENT_WRITE,3);out(4);out(blockPA+OFF_FENCE);out(0x4c454f32); /* cache flush, then the value */
 wait_idle_packet();
 if(!submit("copy to memory"))return -51;
 if(!wait_fence(OFF_FENCE,0x4c454f32))return -52;
 volatile uint32_t *d=(volatile uint32_t *)(blockVA+OFF_DEST);
 uint32_t good=0,untouched=0,badAt=0,badValue=0,outside=0;
 for(uint32_t i=0;i<DEST_W*DEST_H;i++){
  uint32_t v=d[i];
  if(v==FILL_PIXEL)good++;
  else{if(v==PATTERN)untouched++;if(good+1U>i&&!badValue){badAt=i;badValue=v;}}
 }
 for(uint32_t i=0;i<GUARD_BYTES/4U;i++){
  if(((volatile uint32_t *)(blockVA+OFF_GUARD0))[i]!=PATTERN)outside++;
  if(((volatile uint32_t *)(blockVA+OFF_GUARD1))[i]!=PATTERN)outside++;
 }
 IOLog("IOS6LEO GPU pixels: %u of %u right, %u untouched, %u words written outside; first=%08x want=%08x\n",
  (unsigned)good,(unsigned)(DEST_W*DEST_H),(unsigned)untouched,(unsigned)outside,(unsigned)d[0],(unsigned)FILL_PIXEL);
 if(good!=DEST_W*DEST_H)IOLog("IOS6LEO GPU first wrong pixel %u,%u = %08x\n",(unsigned)(badAt%DEST_W),(unsigned)(badAt/DEST_W),(unsigned)badValue);
 return good==DEST_W*DEST_H&&!outside?0:-53;
}
/* true = off. false = not idle, left powered. */
static bool power_off(bool started,bool keepRail)
{
 if(started){
  wr(R_ME_CNTL,0x10000000);
  uint32_t s=rd(R_RBBM_STATUS);
  if(s!=IDLE_STATUS){
   wr(R_PM_OVERRIDE1,0xfffffffe);wr(R_PM_OVERRIDE2,0xffffffff);
   wr(R_SOFT_RESET,0xffffffff);IOSleep(30);wr(R_SOFT_RESET,0);IOSleep(5);
   s=rd(R_RBBM_STATUS);IOLog("IOS6LEO GPU reset before power down, rbbm=%08x\n",(unsigned)s);
   if(s&MH_BUSY_BITS){
    quarantined=true;IOLog("IOS6LEO GPU memory interface still busy: left powered, not used again until reboot\n");return false;
   }
  }
 }
 int r=pcom(PCOM_CLK_DISABLE,CLK_IMEM,0,0);r|=pcom(PCOM_CLK_DISABLE,CLK_GRP,0,0);
 if(!r&&!keepRail)r=pcom(PCOM_RAIL_DISABLE,RAIL_GRP,0,0);
 log_clocks("off");
 return r==0;
}
/* stage 1 = power and chip ID, 2 = and ring, 3 = and fill.
 * One caller at a time (the serial command keeps the busy flag). */
extern "C" int ios6leo_gpu_run(int stage,int keepRail)
{
 int enabled=0;(void)PE_parse_boot_argn("leo_gpu",&enabled,sizeof(enabled));
 if(enabled!=1){IOLog("IOS6LEO GPU off: needs boot argument leo_gpu=1\n");return lastResult=-1;}
 if(quarantined)return lastResult=-2;
 step(1,"buffers and mappings");
 if(!prepare()){IOLog("IOS6LEO GPU no mapping or no contiguous memory\n");return lastResult=-3;}
 step(2,"rail and clocks on");
 int r=power_on();
 if(r){ /* registers untouched */
  if(r!=-10&&!keepRail)(void)pcom(PCOM_RAIL_DISABLE,RAIL_GRP,0,0);
  return lastResult=r;
 }
 bool started=false;
 step(3,"read chip ID");r=identify();
 if(!r&&stage>=2){started=true;step(4,"reset");r=reset_core();}
 if(!r&&stage>=2){step(5,"microcode and ring");r=start_ring();}
 if(!r&&stage>=3){step(6,"64x64 fill and check");r=fill();}
 if(r&&r!=-20)dump("state at failure");
 step(7,"power down");
 if(!power_off(started,keepRail!=0)&&!r)r=-60;
 IOLog("IOS6LEO GPU %s result=%d stage=%d\n",r?"FAILED":"PASSED",r,stage);
 return lastResult=r;
}
extern "C" void ios6leo_gpu_status(uint32_t o[4])
{o[0]=(uint32_t)lastResult;o[1]=lastStep;o[2]=lastChip;o[3]=lastStatus;}
#endif
