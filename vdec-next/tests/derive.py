import sys
N, W = sys.argv[1], sys.argv[2]
t = open(W + r'\video-dec\leo_vdec.h', encoding='utf-8', newline='').read()
crlf = '\r\n' in t
t = t.replace('\r\n', '\n')
def one(a, b):
    global t
    assert t.count(a) == 1, (t.count(a), a)
    t = t.replace(a, b)
one(" * - No buffer address is ever given to the DSP here.\n", " * - No buffer address is ever given to the DSP here. That is leo_vdec_session.h (films), which stands on this file.\n")
one(" uint32_t smsm[3];\n} leo_vdec;", """ uint32_t smsm[3];
 uint32_t owed;                                      /* answers that never came: a late one must not be taken for the next call's */
 void (*note)(void *,const uint8_t *,uint32_t);void *noteFor;   /* asynchronous messages for this session; 0 = only counted */
} leo_vdec;""")
one("   if(msg==0xc0U){v->events++;v->lastEvent=len>=20U?vd_get(v->acc+16):0U;}\n",
    "   if(msg==0xc0U){\n    v->events++;v->lastEvent=len>=20U?vd_get(v->acc+16):0U;\n    if(v->note&&to==v->token)v->note(v->noteFor,v->acc+16,len-16U);\n   }else if(msg==0x80U&&v->owed&&to==v->token){v->owed--;v->strays++;}\n")
open(N + r'\kernel\leo_vdec.h', 'w', encoding='utf-8', newline='').write(t)
print('crlf in source:', crlf, len(t))
