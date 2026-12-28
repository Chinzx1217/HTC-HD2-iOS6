"""apply.py [check | write [my-lock] | undo [my-lock] | out DIR]   camera: preview converted and scaled by the chip, photos with the whole sensor. On top of next9; for the build AFTER B25.
Four files in AppleARMPlatform: IOS6LeoCamera.h, IOS6LeoCameraDevice.h, hd2cam_abi.h, leo_touch_transport.c. Every place exactly once, else nothing is written.
Boot words: leo_camera_chip=0 everything as in B25 (no conversion, no big photo), 1 (default) 512x384, 2 320x240.
            leo_camera_photo=2 (default) 2592x1944, 1 at most 1296x972, 0 only the middle 648x480.
An app library older than next11 gets the B25 pictures from this kernel; the next11 library works with an older kernel.
The first use after a start takes one picture in the B25 way and one from the chip and compares them; if they do not agree, the B25 way stays.
Lens: the code is there, all its limits are 0, so it refuses every move; the transport refuses all three lens registers."""
import os
import sys

N = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(N))
A = W + r'\xnu-hd2\xnu\iokit\Drivers\KernelBuiltIn\ARM\AppleARMPlatform' + '\\'
CAM, DEV, ABI, BUS = (A + n for n in ('IOS6LeoCamera.h', 'IOS6LeoCameraDevice.h', 'hd2cam_abi.h', 'leo_touch_transport.c'))

EDITS = [
    # ---- the lens registers: 0x3132 is the low half of the position and was let through
    (BUS, 'the accelerometer. The lens motor registers 0x3130/0x3131 are refused. */', 'the accelerometer. The lens motor registers 0x3130 to 0x3132 are refused. */'),
    (BUS, '(page==0x31U&&reg!=0x3130U&&reg!=0x3131U);', '(page==0x31U&&(reg<0x3130U||reg>0x3132U));'),
    # ---- interface
    (ABI, '	HD2CAM_START = 0,       /* out: address', '	HD2CAM_START = 0,       /* in, may be left out: HD2CAM_CAN_CHIP. out: address'),
    (ABI, '''number of the picture, mixed (0/1) */
''', '''number of the picture, mixed (0/1), and as a fifth value if asked for: kind of picture */
'''),
    (ABI, '''	HD2CAM_STOP = 3,        /* asks for the end; the kernel needs up to 0.5 s for it */
''', '''	HD2CAM_STOP = 3,        /* asks for the end; the kernel needs up to 0.5 s for it */
	/* from next11 on; an older kernel answers "unsupported" */
	HD2CAM_PHOTO = 4,       /* one raw picture of the whole sensor, please; the preview rests for about a second. Refused if not HD2CAM_CAN_CHIP */
	HD2CAM_PHOTO_GET = 5,   /* out: state, address, width, height, bytes per row. The memory is read only and stays as it is until the next HD2CAM_PHOTO */
	HD2CAM_PROOF = 6,       /* out: state 0 not judged 1 good 2 refused, likeness in percent, then seven mean products, see below */
	HD2CAM_CAN_CHIP = 1,
	/* kind of picture. Not raw: a plane of brightness, one byte per point, then one of colour, half as wide and high, two bytes per point */
	HD2CAM_KIND_RAW = 0,
	HD2CAM_KIND_512 = 1,    /* 512 x 384 */
	HD2CAM_KIND_320 = 2,    /* 320 x 240 */
	HD2CAM_CHIP_BYTES = 512 * 384 * 3 / 2,
	HD2CAM_PHOTO_NONE = 2,  /* state of HD2CAM_PHOTO_GET besides WAITING and NEW: no memory or no good picture */
	/* HD2CAM_PROOF, x = blue - green and y = red - green of the raw picture, c and d = first and second colour byte - 128, all times 16:
	 * xx xy yy xc yc xd yd. From these the program finds out what the two colour bytes mean. */
	HD2CAM_PROOF_VALUES = 9,
'''),
    # ---- camera: shapes
    (CAM, '''static bool camOwnClock,camThrough;                                 /* only during "count" */
''', '''static bool camOwnClock,camThrough;                                 /* only during "count" */
/* What the block delivers. RAW = the middle of the picture, as ever; every value of it is unchanged. CHIP = the whole field, colours made and
 * scaled by the block: brightness plane, then the colour plane, 4:2:0. WIDE = the whole field raw. FULL = every point of the sensor raw,
 * needs cam_mode(true). Only cam_session and what it calls change camPath, and it is RAW again when it returns. */
enum{CAM_PATH_RAW,CAM_PATH_CHIP,CAM_PATH_WIDE,CAM_PATH_FULL};
struct LeoCamShape{uint32_t wide,high,x,y,w,h,row,bytes,ow,oh;};     /* points and lines that come in, window, bytes per row, bytes in all; CHIP: size that goes out */
static unsigned camPath,camChip;                                    /* camChip: 0 off, 1 = 512x384, 2 = 320x240 */
static uint32_t camRoom=CAM_BYTES;                                  /* bytes of the buffer that vfe_start is given */
static bool camSizeLess,camUnsound;                                 /* scaler sizes counted from 0; something was written where it should not */
static LeoCamShape cam_shape(unsigned path)
{
 LeoCamShape s={camWide,camHigh,(camWide-CAM_W)/2U&~1U,(camHigh-CAM_H)/2U&~1U,CAM_W,CAM_H,CAM_ROW,CAM_ROW*CAM_H,0,0};
 if(path!=CAM_PATH_RAW){s.x=s.y=0;s.w=1296;s.h=972;s.row=1728;}
 if(path==CAM_PATH_FULL){s.wide=2608;s.high=1960;s.x=s.y=8;s.w=2592;s.h=1944;s.row=3456;}
 s.bytes=s.row*s.h;
 if(path==CAM_PATH_CHIP){s.ow=camChip==2U?320U:512U;s.oh=s.ow/4U*3U;s.row=s.ow;s.bytes=s.ow*s.oh*3U/2U;}
 return s;
}
'''),
    (CAM, '/* new exposure wanted? done=true: it was written */\n};', '''/* new exposure wanted? done=true: it was written */
 unsigned (*photo)(void *,unsigned what,unsigned path);            /* may be missing. what 0: is a photo wanted? 1: here it is (path, 0 = none). 2: can it read the chip's pictures? */
};'''),
    (CAM, 'CAM_END_SCREEN_OFF,CAM_END_STUCK};', 'CAM_END_SCREEN_OFF,CAM_END_STUCK,CAM_END_PHOTO=100}; /* the last one never leaves cam_session */'),
    # ---- camera: the block
    (CAM, '''/* pa 0 = count only: no path to memory is switched on. pong = second buffer, 0 = the same one */
''', '''/* One plane of CHIP or the raw one: where, height, bytes per row. Register order as Linux vfe_axi_output. */
static void vfe_plane(uint32_t reg,uint32_t pa,uint32_t pong,uint32_t h,uint32_t row)
{
 const uint32_t less=camLess?1U:0;
 vfe_write(reg,pa);vfe_write(reg+4U,pong);vfe_write(reg+8U,(h-less)|(row/8U-less)<<16);vfe_write(reg+12U,1U|(h-less)<<4|(row/8U)<<16);
}
/* Asked back from the block itself before it may start: every plane that is switched on has our address and size and ends a page before the end of our buffer. */
static bool vfe_inside(uint32_t reg,uint32_t pa,uint32_t pong,uint32_t behind,uint32_t h,uint32_t row)
{
 const uint32_t less=camLess?1U:0,a=vfe_read(reg),b=vfe_read(reg+4U),size=vfe_read(reg+8U),step=vfe_read(reg+12U);
 const bool ok=a==pa+behind&&b==pong+behind&&(size&0xfffU)+less==h&&((size>>16&0x3ffU)+less)*8U==row&&(step>>4&0xfffU)+less==h&&(step>>16&0xfffU)*8U==row&&behind+h*row+4096U<=camRoom;
 if(!ok)cam_say("plane %02x reads back as %08x %08x size %08x step %08x, room %u: not started\\n",(unsigned)reg,(unsigned)a,(unsigned)b,(unsigned)size,(unsigned)step,(unsigned)camRoom);
 return ok;
}
/* Colours and scaling. Registers and their fields: Linux msm_vfe8x_proc (demosaic, fov_crop, main_scaler, chroma_enhan, chroma_subsample). The values
 * came from HTC's program there; these are our own: crop 8 points and 6 lines at each edge, 1280x960 -> 512x384 (2.5) or 320x240 (4), exact;
 * step = in * 2^(13+n) / out, n = 3 below 4, 2 from 4 on (Linux camss, a later block of the same family); no noise filter, sharpening, gamma or
 * balance: the program does the last two. Brightness 77 150 29 / 256; colour (blue-green)*128 - (red-green)*43 and (red-green)*128 - (blue-green)*21. */
static void vfe_colours(const LeoCamShape &s)
{
 const uint32_t less=camSizeLess?1U:0,n=1280U/s.ow>=4U?2U:3U,step=(1280U<<(13U+n))/s.ow|n<<20;
 for(uint32_t r=0x1c4;r<=0x1d4;r+=4U)vfe_write(r,0);
 vfe_write(0x1dc,0);vfe_write(0x1e0,1287U|8U<<16);vfe_write(0x1e4,965U|6U<<16);
 vfe_write(0x220,0);
 vfe_write(0x224,128U|128U<<16);vfe_write(0x228,(-43&0x7ff)|(uint32_t)(-43&0x7ff)<<16);
 vfe_write(0x22c,128U|128U<<16);vfe_write(0x230,(-21&0x7ff)|(uint32_t)(-21&0x7ff)<<16);vfe_write(0x234,128U|128U<<16);
 vfe_write(0x238,77);vfe_write(0x23c,150);vfe_write(0x240,29);vfe_write(0x244,0);
 vfe_write(0x270,3);vfe_write(0x274,(1280U-less)|(s.ow-less)<<16);vfe_write(0x278,step);vfe_write(0x27c,0);
 vfe_write(0x280,(960U-less)|(s.oh-less)<<16);vfe_write(0x284,step);vfe_write(0x288,0);
 vfe_write(0x2c0,1U<<4|1U<<5);vfe_write(0x2c4,s.ow-1U);vfe_write(0x2c8,s.oh-1U);
}
/* pa 0 = count only: no path to memory is switched on. pong = second buffer, 0 = the same one */
'''),
    (CAM, ''' const uint32_t x=pa?(camWide-CAM_W)/2U&~1U:0,y=pa?(camHigh-CAM_H)/2U&~1U:0,w=pa?CAM_W:camWide,h=pa?CAM_H:camHigh;
 vfe_write(0x118,0);vfe_write(0x11c,camWide|camHigh<<16);
''', ''' const LeoCamShape s=cam_shape(pa?camPath:(unsigned)CAM_PATH_RAW);const bool chip=pa&&camPath==CAM_PATH_CHIP;
 const uint32_t x=pa?s.x:0,y=pa?s.y:0,w=pa?s.w:camWide,h=pa?s.h:camHigh;
 if(pa&&s.bytes+4096U>camRoom)return false;
 vfe_write(0x118,0);vfe_write(0x11c,s.wide|s.high<<16);
'''),
    (CAM, ''' if(pa){vfe_write(0x40,pa);vfe_write(0x44,pong);const uint32_t less=camLess?1U:0;vfe_write(0x48,(CAM_H-less)|(CAM_ROW/8U-less)<<16);vfe_write(0x4c,1U|(CAM_H-less)<<4|(CAM_ROW/8U)<<16);}
''', ''' if(chip){vfe_plane(0x30,pa,pong,s.oh,s.ow);vfe_plane(0x40,pa+s.ow*s.oh,pong+s.ow*s.oh,s.oh/2U,s.ow);vfe_colours(s);}
 else if(pa)vfe_plane(0x40,pa,pong,s.h,s.row);
 if(pa&&camPath!=CAM_PATH_RAW&&(chip?!vfe_inside(0x30,pa,pong,0,s.oh,s.ow)||!vfe_inside(0x40,pa,pong,s.ow*s.oh,s.oh/2U,s.ow):!vfe_inside(0x40,pa,pong,0,s.h,s.row)))return false;
'''),
    (CAM, 'vfe_write(0x1b0,1);vfe_write(0x1bc,0x9c);vfe_write(0x1c0,0xca);vfe_write(0x10,4);', '''vfe_write(0x1b0,1);vfe_write(0x1bc,0x9c);vfe_write(0x1c0,0xca);
 if(chip)vfe_write(0x2f4,1U<<5);                                     /* Linux switches this conversion on for every raw sensor */
 vfe_write(0x10,chip?1U<<2|1U<<4|1U<<6|1U<<7|1U<<14|1U<<17:4U);     /* CHIP: demux, demosaic, crop, main scaler, colour conversion, colour subsampling */'''),
    (CAM, 'vfe_write(0x114,(edges&3U)<<1|(pa?1U<<10:camThrough?1U<<8:0));', 'vfe_write(0x114,(edges&3U)<<1|(chip?1U<<8:pa?1U<<10:camThrough?1U<<8:0));'),
    (CAM, 'vfe_write(0x2c,pa?1U<<5|1U<<8|1U<<10:0);', 'vfe_write(0x2c,chip?1U<<4|1U<<5:pa?1U<<5|1U<<8|1U<<10:0);'),
    (CAM, 'vfe_write(0x24,pa?2:0);', 'vfe_write(0x24,chip?3:pa?2:0);'),
    # ---- camera: buffers of any size
    (CAM, 'cam_buffer(uint8_t **va,uint32_t *pa,bool cached=false)', 'cam_buffer(uint8_t **va,uint32_t *pa,bool cached=false,uint32_t bytes=CAM_BYTES)'),
    (CAM, '(cached?0:kIOMapInhibitCache),CAM_BYTES,4096);', '(cached?0:kIOMapInhibitCache),bytes,4096);'),
    (CAM, '!(first&4095U)&&first>=CAM_PA_LOW&&first+CAM_BYTES<=CAM_PA_END;', '!(first&4095U)&&first>=CAM_PA_LOW&&first+bytes<=CAM_PA_END;'),
    (CAM, ' for(uint32_t at=0;ok&&at<CAM_BYTES;at+=4096U){IOByteCount n=0;', ' for(uint32_t at=0;ok&&at<bytes;at+=4096U){IOByteCount n=0;'),
    (CAM, ' flush_dcache((vm_offset_t)*va,CAM_BYTES,0);return m;', ' flush_dcache((vm_offset_t)*va,bytes,0);return m;'),
    (CAM, 'ms,fast,spare[2];}camLast;', 'ms,fast,path,photo;int32_t proof[HD2CAM_PROOF_VALUES];uint32_t proofIrq,proofBad;}camLast; /* path of the preview; path of the last photo + 1, + 16 for every one that failed */'),
    (CAM, ' for(uint32_t at=CAM_ROW*CAM_H/4U;at<CAM_BYTES/4U;at++)if(w[at]!=CAM_BLANK)return false;\n return true;', ' for(uint32_t at=cam_shape(camPath).bytes/4U;at<CAM_BYTES/4U;at++)if(w[at]!=CAM_BLANK)return false;\n return true;'),
    (CAM, '#include <pexpert/pexpert.h>\n#endif\n', '#include <pexpert/pexpert.h>\n#endif\n#include "hd2cam_abi.h"\n'),
    # ---- camera: single pictures, proof, photo, lens
    (CAM, '''/* Runs until somebody says stop, pictures stay away for 0.5 s, or a fault.''', '''/* ---- single pictures of cam_session: for the comparison and for a photo ---- */
static void cam_blank(uint8_t *va,uint32_t bytes){uint32_t *w=(uint32_t *)va;for(uint32_t i=0;i<bytes/4U;i++)w[i]=CAM_BLANK;CAM_SYNC();flush_dcache((vm_offset_t)va,bytes,0);}
/* One settled picture. The preview must stand still. true = finished without a fault, every row was written, nothing behind it */
static bool cam_grab(unsigned path,uint8_t *va,uint32_t pa,uint32_t room)
{
 const uint32_t DONE=1U<<18,FATAL=1U<<30|1U<<31,BAD=FATAL|1U<<20|1U<<6|1U;
 const unsigned before=camPath;const uint32_t was=camRoom;const LeoCamShape s=cam_shape(path);
 if(s.bytes+4096U>room||camStuck||camUnsound||cam_quit())return false;
 cam_blank(va,room);camPath=path;camRoom=room;
 unsigned frames=0,empty=0;uint32_t bad=0;const bool on=vfe_start((unsigned)camEdges,pa);
 if(on){
  while(frames<3U&&!bad&&vfe_wait(0x20,DONE|FATAL,400)){const uint32_t irq=vfe_read(0x20);bad=irq&FATAL;vfe_write(0x1c,irq);++frames;}
  (void)cam_alive();vfe_write(0x110,0);IOSleep(path==CAM_PATH_FULL?150:60);(void)cam_alive(); /* one more whole picture, into the same place */
  bad|=vfe_read(0x20)&BAD;
  if(!vfe_stop()){camPath=before;camRoom=was;return false;}           /* camStuck is set */
 }
 camPath=before;camRoom=was;flush_dcache((vm_offset_t)va,room,0);
 const uint32_t *w=(const uint32_t *)va;
 for(uint32_t at=s.bytes/4U;at<room/4U;at++)if(w[at]!=CAM_BLANK){camUnsound=true;cam_say("written behind the picture, path %u\\n",path);return false;}
 for(uint32_t row=0;row<s.bytes/s.row;row++){uint32_t i=0;while(i<s.row/4U&&w[row*s.row/4U+i]==CAM_BLANK)i++;if(i==s.row/4U)++empty;}
 if(!on||frames<3U||bad||empty)cam_say("path %u: started=%u pictures=%u fault=%08x empty rows=%u of %u\\n",path,on?1U:0U,frames,(unsigned)bad,empty,(unsigned)(s.bytes/s.row));
 camLast.proofIrq=bad;camLast.proofBad=empty|frames<<16;
 return on&&frames==3U&&!bad&&!empty;
}
/* The same scene once as ever and once from the chip, 12 x 10 fields of the middle. Likeness of the brightness decides (80 of 100); what the two
 * colour bytes mean goes to the program as sums. A dark or empty scene cannot be judged: then it is used and compared again next time. */
enum{CAM_FX=12,CAM_FY=10};
static struct{unsigned state;int32_t value[HD2CAM_PROOF_VALUES];}camProof; /* state as HD2CAM_PROOF */
static uint32_t cam_likeness(const int32_t (*f)[3],const int32_t (*g)[3],bool *flat)
{
 int64_t a=0,b=0,aa=0,bb=0,ab=0;const int64_t n=CAM_FX*CAM_FY;
 for(unsigned i=0;i<CAM_FX*CAM_FY;i++){const int64_t l=(77*f[i][0]+150*f[i][1]+29*f[i][2])/256,m=g[i][0];a+=l;b+=m;aa+=l*l;bb+=m*m;ab+=l*m;}
 aa=(aa-a*a/n)/1024;bb=(bb-b*b/n)/1024;ab=(ab-a*b/n)/1024;            /* below 2^21 each */
 *flat=aa<n;                                                        /* less than 2 of 255 up and down */
 if(ab<=0||aa<=0||bb<=0)return 0;
 uint32_t r=0;while(r<100U&&(int64_t)(r+1U)*(r+1U)*aa*bb<=ab*ab*10000)++r;
 return r;
}
static void cam_prove(void)
{
 typedef int32_t Field[3];const uint32_t bytes=sizeof(Field)*CAM_FX*CAM_FY;
 Field *f=(Field *)IOMalloc(bytes*2U),*g=f?f+CAM_FX*CAM_FY:0;
 if(!f)return;
 bzero(f,bytes*2U);camProof.state=2;
 if(cam_grab(CAM_PATH_RAW,camLiveVa[0],camLivePa[0],CAM_BYTES)){
  for(uint32_t y=0;y<CAM_H;y++)for(uint32_t x=0;x<CAM_W;x++){         /* green red / blue green, as picture.h; each colour times 16 of 255 */
   const unsigned c=y&1U?(x&1U?1U:2U):(x&1U?0U:1U);f[y/48U*CAM_FX+x/54U][c]+=(int32_t)cam_pixel(camLiveVa[0],x,y);}
  for(unsigned i=0;i<CAM_FX*CAM_FY;i++){f[i][0]=f[i][0]*4/648;f[i][1]=f[i][1]*2/648;f[i][2]=f[i][2]*4/648;}
  for(unsigned less=0;less<2U&&camProof.state==2U&&!camStuck&&!camUnsound;less++){
   camSizeLess=less!=0;
   if(!cam_grab(CAM_PATH_CHIP,camLiveVa[0],camLivePa[0],CAM_BYTES))continue;
   const LeoCamShape s=cam_shape(CAM_PATH_CHIP);const uint8_t *p=camLiveVa[0],*q=p+s.ow*s.oh;
   int64_t sum[7]={0,0,0,0,0,0,0};bool flat=false;bzero(g,bytes);
   for(unsigned j=0;j<CAM_FY;j++)for(unsigned i=0;i<CAM_FX;i++){
    const uint32_t x0=(316U+54U*i)*s.ow/1280U/2U,x1=(370U+54U*i)*s.ow/1280U/2U,y0=(240U+48U*j)*s.ow/1280U/2U,y1=(288U+48U*j)*s.ow/1280U/2U; /* in colour points */
    int32_t *t=g[j*CAM_FX+i];const int32_t n=(int32_t)((x1-x0)*(y1-y0));
    for(uint32_t y=y0;y<y1;y++)for(uint32_t x=x0;x<x1;x++){
     t[0]+=p[2U*y*s.ow+2U*x]+p[2U*y*s.ow+2U*x+1U]+p[(2U*y+1U)*s.ow+2U*x]+p[(2U*y+1U)*s.ow+2U*x+1U];
     t[1]+=q[y*s.ow+2U*x]-128;t[2]+=q[y*s.ow+2U*x+1U]-128;}
    t[0]=t[0]*4/n;t[1]=t[1]*16/n;t[2]=t[2]*16/n;
    const int32_t *r=f[j*CAM_FX+i];const int64_t b=r[2]-r[1],a=r[0]-r[1];
    sum[0]+=b*b;sum[1]+=b*a;sum[2]+=a*a;sum[3]+=b*t[1];sum[4]+=a*t[1];sum[5]+=b*t[2];sum[6]+=a*t[2];
   }
   const uint32_t like=cam_likeness(f,g,&flat);camProof.value[1]=(int32_t)like;
   for(unsigned i=0;i<7U;i++)camProof.value[2U+i]=(int32_t)(sum[i]/(CAM_FX*CAM_FY));
   if(flat){camProof.state=0;break;}
   if(like>=80U)camProof.state=1;
  }
 }
 if(cam_quit())camProof.state=0;                                     /* left in the middle: nothing was found out */
 camProof.value[0]=(int32_t)camProof.state;IOFree(f,bytes*2U);
 cam_say("chip pictures: %s, likeness %d of 100, sizes from %u, sums %d %d %d %d %d %d %d\\n",camProof.state==1U?"good":camProof.state?"REFUSED, as before":"scene too dark to judge",(int)camProof.value[1],camSizeLess?0U:1U,
  (int)camProof.value[2],(int)camProof.value[3],(int)camProof.value[4],(int)camProof.value[5],(int)camProof.value[6],(int)camProof.value[7],(int)camProof.value[8]);
}
/* Every point of the sensor, or back. EVT5 only. The registers and values of Linux s5k3e2fc_setting_PREIODIC_EVT5, in its order and under one hold.
 * Speed, line length and exposure stay, so a line takes as long as before and a picture 65 ms. */
static bool cam_mode(bool full)
{
 static const LeoCamReg on[]={{0x0104,1},{0x034c,0x0a},{0x034d,0x30},{0x034e,0x07},{0x034f,0xa8},{0x0381,1},{0x0383,1},{0x0385,1},{0x0387,1},{0x3014,0},{0x3062,0x01},{0x3063,0x16},{0x0340,0x07},{0x0341,0xb6},
  {0x309e,0x52},{0x309f,0x7b},{0x30a0,0x03},{0x30a1,0x1f},{0x30a2,0x02},{0x30a3,0x15},{0x30a4,0},{0x30a5,0},{0x30a6,0},{0x30a7,0},{0x30a8,0},{0x30a9,0},{0x30aa,0},{0x30ab,0},{0x0104,0}};
 static const LeoCamReg off[]={{0x0104,1},{0x034c,0x05},{0x034d,0x10},{0x034e,0x03},{0x034f,0xcc},{0x0381,1},{0x0383,1},{0x0385,1},{0x0387,3},{0x3014,6},{0x3062,0x00},{0x3063,0xd6},{0x0340,0x03},{0x0341,0xe2},
  {0x309e,0x52},{0x309f,0x3e},{0x30a0,0x03},{0x30a1,0x1f},{0x30a2,0x04},{0x30a3,0x21},{0x30a4,0x04},{0x30a5,0},{0x30a6,0x0c},{0x30a7,0x7c},{0x30a8,0x04},{0x30a9,0},{0x30aa,0x10},{0x30ab,0x84},{0x0104,0}};
 const bool ok=full?cam_table(on,sizeof(on)/sizeof(on[0])):cam_table(off,sizeof(off)/sizeof(off[0]));
 IOSleep(full?140:70);return ok;                                     /* the picture that was under way, and one more */
}
/* One buffer for photos, taken at the first photo and kept until the restart. Its first size decides how big photos can be. */
static IOBufferMemoryDescriptor *camBig;static uint8_t *camBigVa;static uint32_t camBigPa,camBigRoom;
/* Only with the preview standing still. false = the sensor did not go back to the preview: everything has to be started again */
static bool cam_photo(const LeoCamTaker *t)
{
 static const unsigned way[3]={CAM_PATH_FULL,CAM_PATH_WIDE,CAM_PATH_RAW};
 unsigned got=0;bool back=true;int most=2;(void)PE_parse_boot_argn("leo_camera_photo",&most,sizeof(most));
 for(unsigned i=0;i<3U&&!got&&back&&!camStuck&&!camUnsound&&!cam_quit();i++){
  const unsigned path=way[i];const uint32_t room=(cam_shape(path).bytes+4095U)/4096U*4096U+4096U;
  if((int)(2U-i)>most||(path!=CAM_PATH_RAW&&(camWide!=1296U||camHigh!=972U))||(path==CAM_PATH_FULL&&camVersion!=5U))continue;
  if(!camBig){camBig=cam_buffer(&camBigVa,&camBigPa,true,room);if(camBig)camBigRoom=room;else{cam_say("no %u KB in one piece for a photo\\n",(unsigned)(room/1024U));continue;}}
  if(camBigRoom<room)continue;
  bool ok=path!=CAM_PATH_FULL||cam_mode(true);
  if(ok)ok=cam_grab(path,camBigVa,camBigPa,camBigRoom);
  if(path==CAM_PATH_FULL&&!camStuck)back=cam_mode(false)||cam_mode(false);
  if(ok)got=path+1U;else camLast.photo+=16U;
 }
 camLast.photo=(camLast.photo&~15U)|got;cam_say("photo: %s\\n",got==CAM_PATH_FULL+1U?"2592x1944":got==CAM_PATH_WIDE+1U?"1296x972":got?"648x480":"none");
 (void)t->photo(t->who,1,got);return back;
}
/* The lens. Registers and sequence of Linux s5k3e2fx_move_focus: a move in five equal parts, high byte, low byte, a wait after each.
 * Step, furthest position and waits for this module (EVT5) are NOT in that driver, HTC's program gave them. They are 0 here, and 0 refuses every move;
 * besides, leo_touch_transport.c lets no write to 0x3130..0x3132 through. Do not fill in the numbers of the older module (20, 738, 6, 4). */
static const struct{uint16_t step,most;uint8_t coarse,fine;}camLens={0,0,0,0};
static uint32_t camLensAt;
static bool cam_lens(uint32_t to) __attribute__((unused));
static bool cam_lens(uint32_t to)
{
 if(!camLens.step||!camLens.most||!camLens.coarse||!camLens.fine||camLens.most>1023U||to>camLens.most||camLensAt>camLens.most)return false;
 const int32_t from=(int32_t)camLensAt,way=(int32_t)to-from;const bool one=way<=(int32_t)camLens.step&&-way<=(int32_t)camLens.step;
 for(int32_t i=1;i<=5;i++){
  const int32_t at=from+way*i/5;if(at<0||at>(int32_t)camLens.most)return false;
  if(!cam_write(0x3131,(uint32_t)at>>8)||!cam_write(0x3132,(uint32_t)at&255U))return false;
  camLensAt=(uint32_t)at;IOSleep(one?camLens.fine:camLens.coarse);
 }
 return true;
}
static void cam_lens_rest(void){if(camLensAt)(void)cam_lens(0);}      /* before the sensor is switched off */
/* Runs until somebody says stop, pictures stay away for 0.5 s, or a fault.'''),
    # ---- camera: running
    (CAM, '''  unsigned why=t->quit(t->who);if(why)return why;
  if(!cam_alive())return CAM_END_NO_PICTURE;
''', '''  unsigned why=t->quit(t->who);if(why)return why;
  if(!cam_alive())return CAM_END_NO_PICTURE;
  if(step>=6U&&t->photo&&t->photo(t->who,0,0))return CAM_END_PHOTO;  /* never in the middle of an exposure group */
'''),
    (CAM, 'same=a==camLivePa[0]&&b==camLivePa[1];', 'same=a==camLivePa[0]&&b==camLivePa[1]&&!camUnsound;'),
    (CAM, '''  camStartLimit=IOS6LeoCameraBus::now()+4000000000ULL;camTaker=t;
  if(cam_identify()&&cam_stream()&&!cam_quit())on=vfe_start(''', '''  camStartLimit=IOS6LeoCameraBus::now()+6000000000ULL;camTaker=t;camPath=CAM_PATH_RAW;camUnsound=false;
  int chip=1;(void)PE_parse_boot_argn("leo_camera_chip",&chip,sizeof(chip));camChip=chip==1||chip==2?(unsigned)chip:0U;
  const bool may=camChip&&t->photo&&t->photo(t->who,2,0)&&camWide==1296U&&camHigh==972U&&!camOwns;
  if(whole&&may&&camProof.state!=2U){camProof.state=2;camProof.value[0]=2;cam_say("the chip's pictures did not keep running: as before from now on\\n");}
  bool ready=cam_identify()&&cam_stream()&&!cam_quit();
  if(ready&&may&&!camProof.state)cam_prove();
  if(camStuck||camUnsound){unsound=!camStuck;ready=false;why=camStuck?CAM_END_STUCK:CAM_END_FAULT;}
  if(ready&&may&&camProof.state!=2U)camPath=CAM_PATH_CHIP;
  for(unsigned i=0;i<2U&&ready;i++)cam_blank(camLiveVa[i],CAM_BYTES);  /* the two ways end at different places, the guard begins there */
  camLast.path=camPath;for(unsigned i=0;i<HD2CAM_PROOF_VALUES;i++)camLast.proof[i]=camProof.value[i];
  if(ready&&!cam_quit())on=vfe_start('''),
    (CAM, 'const uint32_t ping=vfe_read(0x40),pong=vfe_read(0x44); /* as Linux reads them, while it runs */', '''const uint32_t behind=camPath==CAM_PATH_CHIP?cam_shape(camPath).ow*cam_shape(camPath).oh:0U,ping=vfe_read(0x40)-behind,pong=vfe_read(0x44)-behind; /* as Linux reads them, while it runs */
   if(behind&&(vfe_read(0x30)!=camLivePa[0]||vfe_read(0x34)!=camLivePa[1]))camUnsound=true;'''),
    (CAM, '''   if(!again)break;
   if(!cam_sound(ping,pong)){unsound=true;why=CAM_END_FAULT;break;}
''', '''   if(!again&&why!=CAM_END_PHOTO)break;
   if(!cam_sound(ping,pong)){unsound=true;why=CAM_END_FAULT;break;}
   if(why==CAM_END_PHOTO){
    camStartLimit=IOS6LeoCameraBus::now()+8000000000ULL;
    const bool back=cam_photo(t);why=CAM_END_NO_PICTURE;
    if(camStuck){why=CAM_END_STUCK;break;}
    if(camUnsound){unsound=true;why=CAM_END_FAULT;break;}
    if(!back)break;
    on=vfe_start((unsigned)camEdges,camLivePa[0],camLivePa[1]);continue;
   }
'''),
    (CAM, '''  camTaker=0;camStartLimit=0;
  cam_off();if(camDead||unsound)camStuck=true;''', '''  camTaker=0;camStartLimit=0;cam_lens_rest();
  cam_off();if(camDead||unsound)camStuck=true;'''),
    (CAM, ''' camTaker=0;camStartLimit=0;
 if(!camStuck||unsound)for(''', ''' camTaker=0;camStartLimit=0;camPath=CAM_PATH_RAW;
 if(!camStuck||unsound)for('''),
    # ---- device
    (DEV, ' IOBufferMemoryDescriptor *shared;IOMemoryMap *map;\n', ' IOBufferMemoryDescriptor *shared;IOMemoryMap *map,*bigMap;\n bool canChip,photoWant,photoDone;unsigned photoPath,kind;\n'),
    (DEV, ' static bool light(void *,uint32_t *,uint32_t *,bool);\n', ' static bool light(void *,uint32_t *,uint32_t *,bool);\n static unsigned photo(void *,unsigned,unsigned);\n'),
    (DEV, ' shared=0;map=0;counted=', ' shared=0;map=bigMap=0;canChip=photoWant=photoDone=false;photoPath=kind=0;counted='),
    (DEV, ' if(map){map->release();map=0;}\n', ''' if(map){map->release();map=0;}
 if(bigMap){bigMap->release();bigMap=0;if(camBigVa)bzero(camBigVa,camBigRoom);} /* the thread has ended, so nobody writes there */
'''),
    (DEV, 'if(!last){bcopy(raw,c->shared->getBytesNoCopy(),HD2CAM_BYTES);return;}', 'if(!last){bcopy(raw,c->shared->getBytesNoCopy(),cam_shape(camPath).bytes);c->kind=camPath==CAM_PATH_CHIP?camChip:(unsigned)HD2CAM_KIND_RAW;return;}'),
    (DEV, '''void IOS6LeoCameraClient::work(void *who,wait_result_t)
''', '''unsigned IOS6LeoCameraClient::photo(void *who,unsigned what,unsigned path)
{
 IOS6LeoCameraClient *c=(IOS6LeoCameraClient *)who;
 if(what==2U)return c->canChip?1U:0U;                                 /* set once, before the thread begins */
 IOLockLock(camLock);
 const unsigned r=c->photoWant?1U:0U;
 if(what==1U){c->photoWant=false;c->photoDone=true;c->photoPath=path;}
 IOLockUnlock(camLock);return r;
}
void IOS6LeoCameraClient::work(void *who,wait_result_t)
'''),
    (DEV, 'taker={c,quit,wants,take,light};', 'taker={c,quit,wants,take,light,photo};'),
    (DEV, '  asked=IOS6LeoCameraBus::now();running=true;retain();\n', '  canChip=a->scalarInputCount>=1U&&(a->scalarInput[0]&HD2CAM_CAN_CHIP);\n  asked=IOS6LeoCameraBus::now();running=true;retain();\n'),
    (DEV, 'a->scalarOutput[3]=mixed?1U:0U;a->scalarOutputCount=4;', 'a->scalarOutput[3]=mixed?1U:0U;if(a->scalarOutputCount>=5U){a->scalarOutput[4]=kind;a->scalarOutputCount=5;}else a->scalarOutputCount=4;'),
    (DEV, ' default:r=kIOReturnUnsupported;\n', ''' case HD2CAM_PHOTO:{
  int chip=1;(void)PE_parse_boot_argn("leo_camera_chip",&chip,sizeof(chip));
  if(!canChip||!running||ended||halt||!chip){r=kIOReturnUnsupported;break;}
  if(photoWant){r=kIOReturnBusy;break;}
  photoDone=false;photoWant=true;r=kIOReturnSuccess;break;}
 case HD2CAM_PHOTO_GET:{
  if(a->scalarOutputCount<5U)break;
  for(unsigned i=0;i<5U;i++)a->scalarOutput[i]=0;
  a->scalarOutputCount=5;r=kIOReturnSuccess;
  if(!photoDone){a->scalarOutput[0]=ended||halt||!photoWant?HD2CAM_PHOTO_NONE:HD2CAM_WAITING;break;}
  a->scalarOutput[0]=HD2CAM_PHOTO_NONE;
  if(!photoPath||!camBig)break;
  if(!bigMap)bigMap=camBig->createMappingInTask(current_task(),0,kIOMapAnywhere|kIOMapReadOnly|kIOMapCopybackCache,0,camBigRoom);
  if(!bigMap)break;
  const LeoCamShape s=cam_shape(photoPath-1U);
  a->scalarOutput[0]=HD2CAM_NEW;a->scalarOutput[1]=bigMap->getAddress();a->scalarOutput[2]=s.w;a->scalarOutput[3]=s.h;a->scalarOutput[4]=s.row;break;}
 case HD2CAM_PROOF:
  if(a->scalarOutputCount<HD2CAM_PROOF_VALUES)break;
  for(unsigned i=0;i<HD2CAM_PROOF_VALUES;i++)a->scalarOutput[i]=(uint64_t)(int64_t)camProof.value[i];
  a->scalarOutputCount=HD2CAM_PROOF_VALUES;r=kIOReturnSuccess;break;
 default:r=kIOReturnUnsupported;
'''),
]


def read(p):
    with open(p, 'rb') as f:
        return f.read()


def texts(undo):
    got, bad = {}, 0
    for path, old, new in reversed(EDITS) if undo else EDITS:
        t = got.setdefault(path, read(path))
        eol = b'\r\n' if t.count(b'\r\n') * 2 > t.count(b'\n') else b'\n'
        a, b = (x.encode().replace(b'\n', eol) for x in ((new, old) if undo else (old, new)))
        if t.count(a) != 1 or (not undo and b not in a and t.count(b)):
            print('NO SINGLE MATCH', os.path.basename(path), t.count(a), repr(old[:80]))
            bad = 1
            continue
        got[path] = t.replace(a, b)
    if bad:
        sys.exit('NOTHING WRITTEN')
    return got


def main(args):
    what = args[0] if args else 'check'
    if what not in ('check', 'write', 'undo', 'out') or (what == 'out' and len(args) != 2):
        sys.exit(__doc__)
    new = texts(what == 'undo')
    if what == 'out':
        os.makedirs(args[1], exist_ok=True)
        for p, t in new.items():
            with open(os.path.join(args[1], os.path.basename(p)), 'wb') as f:
                f.write(t)
    if what in ('write', 'undo'):
        lock = W + r'\out\BUILD.lock'
        if os.path.exists(lock) and (len(args) < 2 or args[1] not in open(lock, errors='replace').read()):
            sys.exit('BUILD.lock belongs to somebody else: ' + open(lock, errors='replace').read())
        for p, t in new.items():
            with open(p, 'wb') as f:
                f.write(t)
    print(what, 'OK', [os.path.basename(p) for p in new])


if __name__ == '__main__':
    main(sys.argv[1:])
