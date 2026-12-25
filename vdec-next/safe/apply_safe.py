"""apply_safe.py [write [my-lock] | undo [my-lock]]   first contact with the film decoder made safer. No word: check only.
Goes on a tree with vdec-next\\apply.py (in it since B14s). Changes three of its headers, no new file, no boot argument, nothing at the start.
- Nothing is sent unless the sound's own channel to the DSP is open on both sides, and never after the modem has crashed (own text).
- 100 ms rest after the channel was opened, as in Linux.
- "vdec" shows the SMSM words and the sound's channel as they are now; probe and init show them before and after."""
import os
import sys

sys.dont_write_bytecode = True
H = os.path.dirname(os.path.abspath(__file__))
W = os.path.dirname(os.path.dirname(H))
sys.path.insert(0, W + r'\show3')
import apply as show3  # noqa: E402

A = show3.A
CORE, FILM, DRV = A + r'\leo_vdec.h', A + r'\leo_vdec_session.h', A + r'\IOS6LeoVdec.h'
MARK = b'VDEC_RESET'
EDITS = [
    (CORE, ' VDEC_DEAD=-5          /* dead from before, nothing was written */\n',
     ' VDEC_DEAD=-5,         /* dead from before, nothing was written */\n'
     ' VDEC_RESET=-10        /* the modem or the DSP has announced a crash; nothing was written (-6..-9: leo_vdec_session.h) */\n'),
    (CORE, 'static int vd_find(leo_vdec *v,const leo_vdec_io *io)\n{\n static const char name[]="DAL_AQ_VID";\n',
     'typedef struct {uint32_t tx,rx,txd,rxd,size,cid;} vd_place;\n'
     'static int vd_look(vd_place *v,const leo_vdec_io *io,const char *name)   /* name: 10 letters */\n{\n'),
    (CORE, '  for(i=0;i<sizeof(name);i++)if(io->rd8(io->ctx,e+i)!=(uint8_t)name[i])break;\n  if(i!=sizeof(name))continue;\n',
     '  for(i=0;i<11U;i++)if(io->rd8(io->ctx,e+i)!=(uint8_t)name[i])break;\n  if(i!=11U)continue;\n'),
    (CORE, 'static void vd_state(const leo_vdec *v,const leo_vdec_io *io,uint32_t state)\n',
     '''static int vd_find(leo_vdec *v,const leo_vdec_io *io)
{
 vd_place p;
 if(!vd_look(&p,io,"DAL_AQ_VID"))return 0;
 v->tx=p.tx;v->rx=p.rx;v->txd=p.txd;v->rxd=p.rxd;v->size=p.size;v->cid=p.cid;return 1;
}
/* The sound's channel, only read: our side*16 + the DSP's side; 0x22 = open on both sides, 0xff = not in the table. */
static uint32_t vd_sound(const leo_vdec_io *io)
{
 vd_place t;
 if(!vd_look(&t,io,"DAL_AQ_AUD"))return 0xffU;
 return (vd_r(io,t.tx+VH_STATE)&15U)<<4|(vd_r(io,t.rx+VH_STATE)&15U);
}
/* May anything be sent? The sound must have opened its channel in this start: then this processor is announced and the DSP answers. */
static int vd_ready(leo_vdec *v,const leo_vdec_io *io)
{
 uint32_t i,size=0,state=vd_item(io,85U,&size);
 if(!state||size!=32U)return VDEC_NOT_READY;
 for(i=0;i<3U;i++)v->smsm[i]=vd_r(io,state+i*4U);
 if((v->smsm[1]|v->smsm[2])&0x40U)return VDEC_RESET;
 if((v->smsm[0]&0x129U)!=0x129U||vd_sound(io)!=0x22U)return VDEC_NOT_READY;
 return VDEC_OK;
}
static void vd_state(const leo_vdec *v,const leo_vdec_io *io,uint32_t state)
'''),
    (CORE, ' vd_state(v,io,VS_OPENED);v->ready=1;return VDEC_OK;\n',
     ' vd_state(v,io,VS_OPENED);v->ready=1;\n io->sleep_ms(io->ctx,100U);                                       /* Linux does not speak at once either */\n return VDEC_OK;\n'),
    (CORE, ' uint8_t body[256];uint32_t i,n,state,size=0;int r,end;uint64_t from;\n', ' uint8_t body[256];uint32_t i,n;int r,end;uint64_t from;\n'),
    (CORE, ''' state=vd_item(io,85U,&size);
 if(!state||size!=32U)return VDEC_NOT_READY;
 for(i=0;i<3U;i++)v->smsm[i]=vd_r(io,state+i*4U);
 if(((v->smsm[1]|v->smsm[2])&0x40U)||(v->smsm[0]&0x129U)!=0x129U)return VDEC_NOT_READY;
''', ' if((r=vd_ready(v,io))!=VDEC_OK)return r;\n'),
    (FILM, 'uint8_t big[400];uint32_t state,size=0,i,n;', 'uint8_t big[400];uint32_t i,n;'),
    (FILM, ''' state=vd_item(io,85U,&size);
 if(!state||size!=32U)return VDEC_NOT_READY;
 for(i=0;i<3U;i++)v->smsm[i]=vd_r(io,state+i*4U);
 if(((v->smsm[1]|v->smsm[2])&0x40U)||(v->smsm[0]&0x129U)!=0x129U)return VDEC_NOT_READY;
''', ' if((r=vd_ready(v,io))!=VDEC_OK)return r;\n'),
    (DRV, ' case VDEC_DEAD:return "off since an earlier error, restart the phone; nothing was sent";\n',
     ' case VDEC_DEAD:return "off since an earlier error, restart the phone; nothing was sent";\n'
     ' case VDEC_RESET:return "the modem has crashed (sound is gone too), restart the phone; nothing was sent";\n'),
    (DRV, 'static uint32_t vdec_token(void)', '''/* Reads only: what the three processors have announced, and the sound's channel. */
static void vdec_now_line(const char *when)
{
 static const char *const side[8]={"closed","opening","open","flushing","closing","reset","?","?"};
 uint32_t size=0,state=vdec_map()?vd_item(&vdecIO,85U,&size):0U,sound;
 if(!state||size!=32U){usb_printf(" %s: no shared state\\n",when);return;}
 uint32_t apps=vd_r(&vdecIO,state),modem=vd_r(&vdecIO,state+4U),q6=vd_r(&vdecIO,state+8U);sound=vd_sound(&vdecIO);
 usb_printf(" %s: SMSM %x %x %x%s%s",when,(unsigned)apps,(unsigned)modem,(unsigned)q6,(modem&0x40U)?", MODEM CRASHED":"",(q6&0x40U)?", DSP CRASHED":"");
 if(sound==0xffU)usb_printf(", no sound channel\\n");
 else usb_printf(", sound channel: phone %s, DSP %s\\n",side[sound>>4&7U],side[sound&7U]);
}
static uint32_t vdec_token(void)'''),
    (DRV, ' int r=vdec_map()?leo_vdec_run(&vdec,&vdecIO,vdec_token(),vdecLines):(int)VDEC_NOT_READY;\n',
     ' vdec_now_line("before");\n int r=vdec_map()?leo_vdec_run(&vdec,&vdecIO,vdec_token(),vdecLines):(int)VDEC_NOT_READY;\n'),
    (DRV, ' usb_printf("vdec %s: %s\\n",vdecLines?"init":"probe",vdec_word(r));vdec_print();\n',
     ' usb_printf("vdec %s: %s\\n",vdecLines?"init":"probe",vdec_word(r));vdec_print();vdec_now_line("after");\n'),
    (DRV, ' vdecLast=r;vdec_print();usb_printf("hd2> ");\n', ' vdecLast=r;vdec_print();vdec_now_line("after");usb_printf("hd2> ");\n'),
    (DRV, 'usb_printf("vdec: %s\\n",vdec_word(vdecLast));vdec_print();}\n', 'usb_printf("vdec: %s\\n",vdec_word(vdecLast));vdec_print();vdec_now_line("now");}\n'),
]


def read(f):
    with open(f, 'rb') as i:
        return i.read()


def build(undo=False, start=None):
    show3.EDITS, was = EDITS, show3.EDITS
    try:
        return show3.build(undo, start)
    finally:
        show3.EDITS = was


def main():
    mode = sys.argv[1] if len(sys.argv) > 1 else 'check'
    if mode not in ('check', 'write', 'undo'):
        sys.exit(__doc__)
    there = MARK in read(CORE)
    if there != (mode == 'undo'):
        sys.exit('NOTHING WRITTEN: it is %s in the tree' % ('already' if there else 'not'))
    text = build(mode == 'undo')
    print('%d files, all %d places found' % (len(text), len(EDITS)))
    if mode == 'check':
        return
    if os.path.exists(W + r'\out\BUILD.lock') and sys.argv[2:] != ['my-lock']:
        sys.exit('NOTHING WRITTEN: out\\BUILD.lock is there')
    for f, t in text.items():
        with open(f, 'wb') as o:
            o.write(t)
    print({'write': 'WRITTEN', 'undo': 'UNDONE'}[mode])


if __name__ == '__main__':
    main()
