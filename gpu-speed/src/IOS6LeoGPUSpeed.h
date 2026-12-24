/*
 * Serial command "gpu time": what costs time on the Adreno 200. Included by IOS6LeoGPU.cpp only, runs only from that command,
 * and never while GL has the GPU.
 *
 * The clock question to the modem only reads (command 67); no rate, voltage or bus setting is changed anywhere here. Every wait has a limit:
 * the modem call 3 s, a picture 0.5 s. Each trial switch (hd2gl_try) is timed and its picture compared with the one made without it.
 * Own code.
 */
enum { SPEED_FRAMES_EACH=8, SPEED_SCENES=5, SPEED_WORDS=1024, SPEED_SMALL=24 };
enum { PCOM_CLK_GET_KHZ=67, CLK_MDP=9 };
enum { R_CNT1_SELECT=0x395, R_CNT1_LO=0x397, R_PERFMON=0x444 }; /* counter 1, and reset 0 / count 1 / stop 2 */
static uint32_t speedList[SPEED_WORDS];
static const char *const speedName[SPEED_SCENES]={"clear and copy out","5 clears and copy out","clear, 1 full layer, copy out",
 "clear, 5 full layers, copy out","clear, 24 small draws, copy out"};

static int speed_list(uint32_t scene,struct hd2gl_view *view)
{
 uint32_t clears=scene==1?5U:1U,draws=scene==2?1U:scene==3?5U:scene==4?(uint32_t)SPEED_SMALL:0,n=clears+draws,at=0;
 bzero(speedList,sizeof(speedList));
 struct hd2gl_list *l=(struct hd2gl_list *)speedList;
 struct hd2gl_surface *s=(struct hd2gl_surface *)(l+1);struct hd2gl_command *c=(struct hd2gl_command *)(s+2);
 l->magic=HD2GL_MAGIC;l->version=HD2GL_VERSION;l->surfaces=2;l->commands=n;l->vertices=6;
 l->bytes=sizeof(*l)+2U*sizeof(*s)+n*sizeof(*c)+6U*sizeof(struct hd2gl_vertex);
 if(l->bytes>sizeof(speedList))return -1;
 s[0].kind=s[1].kind=HD2GL_BUFFER;s[0].id=1;s[1].id=2;s[0].format=s[1].format=HD2GL_RGBA8;
 s[0].width=PIC_W;s[0].height=PIC_H;s[0].stride=PIC_ROW;s[1].width=TEX_W;s[1].height=TEX_H;s[1].stride=TEX_ROW;
 for(uint32_t i=0;i<n;i++){
  c[i].w=PIC_W;c[i].h=PIC_H;
  if(i<clears){c[i].op=HD2GL_CLEAR;for(unsigned k=0;k<4U;k++)c[i].color[k]=(uint8_t)(BACK_PIXEL>>(8U*k));continue;}
  uint32_t d=i-clears;
  c[i].op=HD2GL_DRAW;c[i].count=6;c[i].unit[0].surface=1;
  c[i].program=(d&1U)?HD2GL_P_TEX:HD2GL_P_COLOR_TEX;             /* two programs, so changing them is in it */
  c[i].blend=1;c[i].src=HD2GL_F_ONE;c[i].dst=HD2GL_F_1_SRCA;
  if(scene==4){c[i].x=(uint16_t)(8U+d%6U*48U);c[i].y=(uint16_t)(20U+d/6U*110U);c[i].w=c[i].h=40;}
 }
 (void)corners6((uint32_t *)(c+n),0x3f800000U,0x80808080U);      /* the whole picture, half see-through */
 int r=hd2gl_check(speedList,l->bytes,resolve_surface,0,view,&at);
 if(r)IOLog("IOS6LEO GPU time list refused: rule %d at %u\n",r,(unsigned)at);
 return r;
}
/* one number for the picture; outside = words changed around it */
static uint32_t speed_sum(uint32_t *outside)
{
 volatile uint32_t *d=(volatile uint32_t *)(bigVA+BIG_PIC);uint32_t h=2166136261U,bad=0;
 for(uint32_t i=0;i<PIC_W*PIC_H;i++)h=(h^d[i])*16777619U;
 for(uint32_t i=0;i<GUARD_BYTES/4U;i++){
  if(((volatile uint32_t *)(bigVA+BIG_GUARD0))[i]!=PATTERN)bad++;
  if(((volatile uint32_t *)(bigVA+BIG_GUARD1))[i]!=PATTERN)bad++;
 }
 *outside=bad;return h;
}
/* The GPU counts its own clock while it draws the list in cmd. what 0 = every clock, 1 = clocks in which it was busy.
 * Select 1 is what the HD2 Linux driver uses; that 0 is "every clock" is from memory and not proven. */
static int speed_count(uint32_t what,uint32_t words,uint32_t fence)
{
 uint32_t over=rd(R_PM_OVERRIDE2),us=0;
 wr(R_PERFMON,2);wr(R_PERFMON,0);wr(R_PM_OVERRIDE2,over|0x40U);wr(R_CNT1_SELECT,what);wr(R_PERFMON,1);
 pkt3(OP_INDIRECT,2);out(bigPA+BIG_CMD);out(words);
 bool ok=finish_frame(fence,&us);
 if(!ok)return -77;                                              /* the caller powers off, the registers go with it */
 wr(R_PERFMON,2);uint32_t n=rd(R_CNT1_LO);
 wr(R_PERFMON,0);wr(R_CNT1_SELECT,0);wr(R_PM_OVERRIDE2,over);
 IOLog("IOS6LEO GPU time counter %u: %u clocks in %u us = about %u kHz%s\n",(unsigned)what,(unsigned)n,(unsigned)us,
  (unsigned)(us?(uint64_t)n*1000ULL/us:0),n?"":" (did not count)");
 return 0;
}
static int speed_flushes(uint32_t events,uint32_t *fence)
{
 uint32_t total=0,longest=0,us=0;
 for(uint32_t i=0;i<SPEED_FRAMES_EACH;i++){
  for(uint32_t k=0;k<events;k++){pkt3(OP_EVENT_WRITE,1);out(6);}
  if(events)wait_idle_packet();
  if(!finish_frame((*fence)++,&us))return -77;
  total+=us;if(us>longest)longest=us;
 }
 IOLog("IOS6LEO GPU time %u flushes: average %u us, longest %u us\n",(unsigned)events,(unsigned)(total/SPEED_FRAMES_EACH),(unsigned)longest);
 return 0;
}
static int speed_scenes(void)
{
 static const uint8_t trial[5]={0,HD2GL_TRY_FLUSH,HD2GL_TRY_IDLE,HD2GL_TRY_HIDDEN,HD2GL_TRY_FLUSH|HD2GL_TRY_IDLE|HD2GL_TRY_HIDDEN};
 static const uint8_t ask[3]={CLK_GRP,CLK_IMEM,CLK_MDP};static const char *const askName[3]={"GPU","GPU memory","display"};
 uint32_t right[SPEED_SCENES],base[2],words=0,us=0,fence=0x4c470000U,n;struct hd2gl_view view;int r,wrong=0;
 uint32_t *cmd=(uint32_t *)(bigVA+BIG_CMD);
 for(unsigned i=0;i<3U;i++){uint32_t khz=0;if(!pcom(PCOM_CLK_GET_KHZ,ask[i],0,&khz))IOLog("IOS6LEO GPU time modem says %s clock %u kHz\n",askName[i],(unsigned)khz);}
 for(uint32_t i=0;i<BIG_BYTES/4U;i++)((volatile uint32_t *)bigVA)[i]=i>=BIG_GUARD0/4U?PATTERN:0;
 for(uint32_t y=0;y<TEX_H;y++)for(uint32_t x=0;x<TEX_W;x++)((volatile uint32_t *)(bigVA+BIG_TEX))[y*(TEX_ROW/4U)+x]=tex_pixel(x,y);
 base[0]=bigPA+BIG_PIC;base[1]=bigPA+BIG_TEX;
 n=hd2gl_pm4_init(cmd,BIG_CMD_WORDS);if(!n)return -72;
 for(uint32_t i=0;i<n;i++)out(cmd[i]);
 if(!submit("state"))return -73;
 if((r=speed_flushes(0,&fence))||(r=speed_flushes(1,&fence))||(r=speed_flushes(12,&fence)))return r;
 for(uint32_t t=0;t<sizeof(trial);t++)for(uint32_t scene=0;scene<SPEED_SCENES;scene++){
  uint32_t total=0,longest=0,outside=0,sum;
  hd2gl_try=trial[t];
  if(speed_list(scene,&view))return -71;
  r=hd2gl_pm4_build(&view,base,bigPA+BIG_VERTS,(struct hd2gl_vertex *)(bigVA+BIG_VERTS),cmd,BIG_CMD_WORDS,&words);
  if(r||!words){IOLog("IOS6LEO GPU builder refused: %d\n",r);return -72;}
  for(uint32_t i=0;i<PIC_BYTES/4U;i++)((volatile uint32_t *)(bigVA+BIG_PIC))[i]=PATTERN;
  barrier();
  for(uint32_t i=0;i<SPEED_FRAMES_EACH;i++){
   pkt3(OP_INDIRECT,2);out(bigPA+BIG_CMD);out(words);
   if(!finish_frame(fence++,&us)){IOLog("IOS6LEO GPU time stopped at: %s, try %u\n",speedName[scene],(unsigned)trial[t]);return -77;}
   total+=us;if(us>longest)longest=us;
   IOSleep(2);                                                   /* the rest of iOS wants to run too */
  }
  sum=speed_sum(&outside);if(!t)right[scene]=sum;
  bool same=sum==right[scene]&&!outside;if(!same)wrong++;
  IOLog("IOS6LEO GPU time try %u, %s: average %u us, longest %u us, %u words, picture %s\n",(unsigned)trial[t],speedName[scene],
   (unsigned)(total/SPEED_FRAMES_EACH),(unsigned)longest,(unsigned)words,outside?"WROTE OUTSIDE":same?"same":"DIFFERENT");
  if(outside)return -78;
  if(!t&&scene==3U&&((r=speed_count(0,words,fence++))||(r=speed_count(1,words,fence++))))return r;
 }
 if(wrong)IOLog("IOS6LEO GPU time: %d pictures differ; the switches named DIFFERENT above must stay off\n",wrong);
 return 0;
}
static int speed_test(void)
{
 uint32_t was=hd2gl_try;int r=speed_scenes();
 hd2gl_try=was;return r;
}
