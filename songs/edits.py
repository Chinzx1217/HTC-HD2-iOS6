"""The changes of apply.py as pairs (file, old text, new text). Every old text must be there exactly once; undo runs them backwards."""
P, K = 'leo_ptp.h', 'IOS6LeoPtp.h'
EDITS = [
    # ---------------------------------------------------------------- leo_ptp.h
    (P, ''' * no operation that writes, deletes or formats, so nothing can get lost and
 * nobody can take the phone for a place to keep files.
''', ''' * no operation that deletes or formats, so nothing can get lost.
 * With p->musicRoot (boot argument leo_music, on unless 0) there is a second folder "Music" beside DCIM. It takes
 * NEW sound files, nothing else: no other kind, no folder, no overwriting, never into DCIM. The PC then gets the MTP
 * answers it needs before it copies a file to a device (property lists 0x9801 to 0x9803). Without musicRoot: as before.
'''),
    (P, ''' LP_NAME=48,               /* file name with its 0; longer names are left out */
''', ''' LP_NAME=128,              /* file name with its 0; longer names are left out, those of new songs are cut */
'''),
    (P, ' LP_PATH=192,LP_STORAGE', ' LP_PATH=256,LP_NOTE=1024,LP_STORAGE'),
    (P, 'enum { LP_IDLE=0,LP_RUN,LP_FILE,LP_ZERO,LP_REPLY };\n', 'enum { LP_IDLE=0,LP_RUN,LP_FILE,LP_ZERO,LP_REPLY,LP_TAKE /* data from the PC */ };\n'),
    (P, 'LP_BAD_PARAM=0x201d,LP_OPENED=0x201e\n};\n', '''LP_BAD_PARAM=0x201d,LP_OPENED=0x201e,
 LP_BAD_FORMAT=0x200b,LP_FULL=0x200c,LP_DENIED=0x200f,LP_NO_INFO=0x2015,LP_BAD_DATA=0x2006,LP_BAD_PROP=0xa801
};
'''),
    (P, ' void (*drop)(void *ctx,void *,uint32_t);\n};\n', ''' void (*drop)(void *ctx,void *,uint32_t);
 /* only used with musicRoot */
 void *(*create)(void *ctx,const char *path);                     /* a new file, or one of 0 bytes; 0 = no */
 int (*write)(void *ctx,void *file,uint64_t at,const uint8_t *,uint32_t); /* 0 = all of it is written */
 int (*finish)(void *ctx,void *file,int good);                    /* closes; good = 0: the file is emptied. 0 = fine */
 uint64_t (*room)(void *ctx,uint64_t *total);                     /* bytes that may still come */
};
'''),
    (P, 'uint16_t code,reply;uint32_t replyArg,replyArgs;\n', 'uint16_t code,reply;uint32_t replyArg,replyArgs,replyMore[2];\n'),
    (P, ' uint32_t commands,refused,bytes,failed;\n};\n', ''' uint32_t commands,refused,bytes,failed;
 const char *musicRoot;uint32_t music;           /* number of the folder Music, 0 = not there */
 void *put;uint32_t putObject,putSize,putAt;int putBad; /* the song that is coming */
 uint32_t took,announced,noteAt,songs;uint8_t note[LP_NOTE];
};
'''),
    (P, 'static int lp_path(struct leo_ptp *p,uint32_t i,char out[LP_PATH])\n{\n', '''/* 0 = not a sound file that the phone's importer takes */
static uint32_t lp_sound(const char *name,uint32_t n)
{
 static const struct { char end[6];uint16_t format; } known[]={{".MP3",0x3009},{".M4A",0xb903},{".AAC",0xb903},{".WAV",0x3008},{".AIF",0x3007},{".AIFF",0x3007}};
 for(uint32_t i=0;i<sizeof(known)/sizeof(known[0]);i++){
  uint32_t k=0,j=0;while(known[i].end[k])k++;
  if(n<=k)continue;
  for(;j<k;j++){char c=name[n-k+j];if(c>='a'&&c<='z')c=(char)(c-32);if(c!=known[i].end[j])break;}
  if(j==k)return known[i].format;
 }
 return 0;
}
/* DCIM and Music: folders without a folder above them */
static int lp_top(const struct leo_ptp *p,uint32_t i){return !i||(p->music&&i==p->music);}
static int lp_path(struct leo_ptp *p,uint32_t i,char out[LP_PATH])
{
 if(p->music&&(i==p->music||lp_at(p,i)->parent==p->music)){
  uint32_t m=0;const char *name=lp_at(p,i)->name;
  for(const char *s=p->musicRoot;*s;s++){if(m>=LP_PATH-1U)return 0;out[m++]=*s;}
  if(i!=p->music){if(m>=LP_PATH-1U)return 0;out[m++]='/';for(;*name;name++){if(m>=LP_PATH-1U)return 0;out[m++]=*name;}}
  out[m]=0;return 1;
 }
'''),
    (P, 'struct leo_ptp *p=(struct leo_ptp *)arg;uint32_t format=dir?0x3001U:lp_format(name,n);\n',
     'struct leo_ptp *p=(struct leo_ptp *)arg;const int song=p->music&&p->scanParent==p->music;\n uint32_t format=dir?0x3001U:song?lp_sound(name,n):lp_format(name,n);\n'),
    (P, '  if(!(o->flags&LP_GONE)&&lp_same(', '  if(!(p->music&&k==p->music)&&!(o->flags&LP_GONE)&&lp_same('),
    (P, '  o->name[i]=0;o->mtime=0;o->parent=0;o->format=0x3001;o->flags=0;p->count=1;\n }\n', '''  o->name[i]=0;o->mtime=0;o->parent=0;o->format=0x3001;o->flags=0;p->count=1;p->music=0;
  struct lp_info there;
  if(p->musicRoot&&!p->ops.info(p->ctx,p->musicRoot,&there)&&there.dir){
   static const char title[]="Music";o=lp_at(p,1);
   for(i=0;i<LP_NAME;i++)o->name[i]=i<sizeof(title)?title[i]:0;
   o->mtime=0;o->parent=0;o->format=0x3001;o->flags=0;p->music=1;p->count=2;
  }
 }
'''),
    (P, ' p->known=p->count;p->hint=1;p->scanParent=0;\n', ' if(p->music)lp_at(p,p->music)->flags|=LP_SEEN;\n p->known=p->count;p->hint=1;p->scanParent=0;\n'),
    (P, '/* The PC stopped a copy: the session goes on. */\nstatic void lp_cancel(struct leo_ptp *p){lp_shut(p);p->state=LP_IDLE;}\n',
     '''/* A song that did not come whole: emptied and not shown. */
static void lp_abort(struct leo_ptp *p)
{
 if(!p->put)return;
 (void)p->ops.finish(p->ctx,p->put,0);p->put=0;p->failed++;
 lp_at(p,p->putObject)->flags=LP_GONE;p->putObject=0;
}
/* The PC stopped a copy: the session goes on. */
static void lp_cancel(struct leo_ptp *p){lp_shut(p);lp_abort(p);p->state=LP_IDLE;}
'''),
    (P, ' lp_cancel(p);p->session=0;p->count=0;', ' lp_cancel(p);p->session=0;p->count=0;p->music=0;'),
    (P, 'static uint8_t *lp_device(uint8_t *o)\n{\n', '''/* ---- what a PC asks before it copies a file to a device (MTP) ---- */
static const uint16_t lp_props[]={0xdc01,0xdc02,0xdc03,0xdc04,0xdc07,0xdc09,0xdc0b,0xdc41,0xdc44};
static uint32_t lp_kind(uint32_t prop) /* data type, 0 = not known here */
{
 switch(prop){
 case 0xdc01:case 0xdc0b:return 6;       /* storage, parent: u32 */
 case 0xdc02:case 0xdc03:return 4;       /* format, protection: u16 */
 case 0xdc04:return 8;                   /* size: u64 */
 case 0xdc41:return 10;                  /* number that stays: u128 */
 case 0xdc07:case 0xdc09:case 0xdc44:return 0xffff; /* file name, date, name */
 }
 return 0;
}
static uint8_t *lp_describe_prop(uint8_t *o,uint32_t prop)
{
 uint32_t kind=lp_kind(prop),n=kind==6?4U:kind==4?2U:kind==8?8U:kind==10?16U:1U;
 o=lp_p16(lp_p16(o,prop),kind);*o++=0;                       /* 0 = can only be read */
 while(n--)*o++=0;                                           /* default: 0 or no text */
 o=lp_p32(o,0);*o++=0;return o;
}
static uint8_t *lp_device_mtp(uint8_t *o)
{
 static const uint16_t operations[]={0x1001,0x1002,0x1003,0x1004,0x1005,0x1006,0x1007,0x1008,0x1009,0x100a,0x100c,0x100d,0x101b,0x9801,0x9802,0x9803};
 static const uint16_t events[]={0x4002,0x4003},formats[]={0x3001,0x3801,0x380b,0x380d,0x3807,0x300d,0x3000,0x3009,0xb903,0x3008,0x3007};
 o=lp_p16(o,100);o=lp_p32(o,6);o=lp_p16(o,100);o=lp_text(o,"microsoft.com: 1.0;");o=lp_p16(o,0);
 o=lp_codes(o,operations,sizeof(operations)/2);o=lp_codes(o,events,sizeof(events)/2);
 o=lp_codes(o,0,0);o=lp_codes(o,0,0);o=lp_codes(o,formats,sizeof(formats)/2);
 o=lp_text(o,"HD2-iOS6");o=lp_text(o,"HTC HD2 (iOS 6)");o=lp_text(o,"6.1.6");return lp_text(o,"LEO000002");
}
static uint8_t *lp_device(uint8_t *o)
{
'''),
    (P, '  if(parent==0xffffffffU?i!=0:parent?!i||o->parent+1U!=parent:0)continue;\n',
     '  if(parent==0xffffffffU?!lp_top(p,i):parent?lp_top(p,i)||o->parent+1U!=parent:0)continue;\n'),
    (P, 'o=lp_p16(o,k->format);o=lp_p16(o,1); /* 1 = read only */\n',
     'o=lp_p16(o,k->format);o=lp_p16(o,p->music&&(handle==p->music+1U||k->parent==p->music)?0:1); /* 1 = read only */\n'),
    (P, ' o=lp_p32(o,handle==1U?0:k->parent+1U);', ' o=lp_p32(o,lp_top(p,handle-1U)?0:k->parent+1U);'),
    (P, '/* Opens the file and says which bytes go out.', '''static uint8_t *lp_value(struct leo_ptp *p,uint8_t *o,uint32_t handle,uint32_t prop)
{
 char path[LP_PATH];struct lp_info v;struct lp_object *k=lp_find(p,handle,path);
 if(!k)return 0;
 p->reply=LP_BAD_PROP;if(!lp_kind(prop))return 0;
 p->reply=LP_BAD_HANDLE;if(p->ops.info(p->ctx,path,&v))return 0;
 p->reply=LP_OK;
 switch(prop){
 case 0xdc01:return lp_p32(o,LP_STORAGE);
 case 0xdc02:return lp_p16(o,k->format);
 case 0xdc03:return lp_p16(o,p->music&&(handle==p->music+1U||k->parent==p->music)?0:1);
 case 0xdc04:if(v.dir)v.size=0;return lp_p32(lp_p32(o,(uint32_t)v.size),(uint32_t)(v.size>>32));
 case 0xdc09:return lp_date(o,v.mtime);
 case 0xdc0b:return lp_p32(o,lp_top(p,handle-1U)?0:k->parent+1U);
 case 0xdc41:{ /* from the path, so that it is the same after the next plugging in */
  uint32_t a=2166136261U,b=5381U;for(const char *s=path;*s;s++){a=(a^(uint8_t)*s)*16777619U;b=b*33U+(uint8_t)*s;}
  return lp_p32(lp_p32(lp_p32(lp_p32(o,a),b),0),0x4c454f32U);}
 }
 return lp_text(o,k->name);
}
/* ---- a new song: SendObjectInfo says what comes, SendObject brings it ---- */
/* UTF-16 of the PC to UTF-8. A name that is too long is cut before its ending. 0 = cannot be used. */
static uint32_t lp_name_in(const uint8_t *b,uint32_t have,char out[LP_NAME])
{
 char all[3*255+1];uint32_t n=0,dot=0;
 if(!have||have<1U+2U*b[0])return 0;
 for(uint32_t i=0;i<b[0];i++){
  uint32_t c=lp_g16(b+1+2U*i),d=0;if(!c)break;
  if(c>=0xd800U&&c<0xdc00U&&i+1U<b[0]&&(d=lp_g16(b+3+2U*i))>=0xdc00U&&d<0xe000U){c=0x10000U+((c-0xd800U)<<10)+(d-0xdc00U);i++;}
  else if(c>=0xd800U&&c<0xe000U)c='_';
  if(c<32U||c==127U||c=='/'||c==':')c='_';
  if(c<0x80U){if(c=='.')dot=n;all[n++]=(char)c;}
  else if(c<0x800U){all[n++]=(char)(0xc0U|c>>6);all[n++]=(char)(0x80U|(c&63U));}
  else if(c<0x10000U){all[n++]=(char)(0xe0U|c>>12);all[n++]=(char)(0x80U|(c>>6&63U));all[n++]=(char)(0x80U|(c&63U));}
  else{all[n++]=(char)(0xf0U|c>>18);all[n++]=(char)(0x80U|(c>>12&63U));all[n++]=(char)(0x80U|(c>>6&63U));all[n++]=(char)(0x80U|(c&63U));}
 }
 if(!dot||n-dot>8U)return 0;                  /* no ending, or a name that starts with a point */
 uint32_t end=n-dot,k=dot;
 if(k+end>=LP_NAME){k=LP_NAME-1U-end;while(k&&((uint8_t)all[k]&0xc0U)==0x80U)k--;}
 if(!k||all[0]=='.')return 0;
 for(uint32_t i=0;i<k;i++)out[i]=all[i];
 for(uint32_t i=0;i<end;i++)out[k+i]=all[dot+i];
 for(uint32_t i=k+end;i<LP_NAME;i++)out[i]=0;
 return k+end;
}
static void lp_offer(struct leo_ptp *p)
{
 char name[LP_NAME],path[LP_PATH];const uint8_t *b=p->note;struct lp_info v;
 lp_abort(p);p->reply=LP_BAD_DATA;
 if(p->noteAt<53U)return;
 p->reply=LP_BAD_STORAGE;if(p->arg[0]&&p->arg[0]!=LP_STORAGE&&p->arg[0]!=0xffffffffU)return;
 p->reply=LP_DENIED;if(!p->music||p->arg[1]!=p->music+1U)return;       /* only into Music */
 p->reply=LP_BAD_FORMAT;if(lp_g16(b+4)==0x3001U)return;                /* no folders */
 uint32_t size=lp_g32(b+8),n=lp_name_in(b+52,p->noteAt-52U,name),format=n?lp_sound(name,n):0;
 if(!format)return;
 p->reply=LP_FULL;if(size>0x7fffffffU||p->ops.room(p->ctx,0)<size||p->count>=LP_MOST)return;
 if(!p->block[p->count/LP_BLOCK]){
  void *more=p->ops.grab(p->ctx,LP_BLOCK*sizeof(struct lp_object));if(!more)return;
  p->block[p->count/LP_BLOCK]=(struct lp_object *)more;
 }
 struct lp_object *o=lp_at(p,p->count);
 for(uint32_t i=0;i<LP_NAME;i++)o->name[i]=name[i];
 o->mtime=0;o->parent=(uint16_t)p->music;o->format=(uint16_t)format;o->flags=LP_GONE; /* shown when it is whole */
 p->reply=LP_DENIED;if(!lp_path(p,p->count,path))return;
 int there=!p->ops.info(p->ctx,path,&v);
 if(there&&(v.dir||v.size))return;                                     /* never over another file */
 if((p->put=p->ops.create(p->ctx,path))==0){p->reply=LP_ERROR;return;}
 if(there)for(uint32_t i=1;i<p->count;i++){ /* the empty rest of an earlier copy */
  struct lp_object *x=lp_at(p,i);if(i!=p->music&&!(x->flags&LP_GONE)&&lp_same(x,p->music,name,n))x->flags=LP_GONE;}
 p->putObject=p->count++;p->putSize=size;p->putAt=0;p->putBad=0;
 p->replyArg=LP_STORAGE;p->replyMore[0]=p->music+1U;p->replyMore[1]=p->putObject+1U;p->replyArgs=3;p->reply=LP_OK;
}
static void lp_stored(struct leo_ptp *p)
{
 if(!p->put){p->reply=LP_NO_INFO;return;}
 if(p->putBad||p->putAt!=p->putSize){p->reply=p->putBad?LP_FULL:LP_INCOMPLETE;lp_abort(p);return;}
 int bad=p->ops.finish(p->ctx,p->put,1);p->put=0;
 if(bad){p->reply=LP_ERROR;p->failed++;return;}
 lp_at(p,p->putObject)->flags=LP_SEEN;p->songs++;p->reply=LP_OK;
 p->signature=p->signatureSeen=lp_signature(p); /* this change is known */
}
/* Data of the PC in pieces of any size; the container's head may come alone. */
static void lp_data(struct leo_ptp *p,const uint8_t *b,uint32_t n)
{
 if(p->state!=LP_TAKE||!n)return;
 if(!p->took){
  if(n<12U||lp_g16(b+4)!=2U||lp_g16(b+6)!=p->code||lp_g32(b)<12U||(p->code==0x100dU&&lp_g32(b)==0xffffffffU)){lp_abort(p);p->reply=LP_BAD_DATA;p->state=LP_REPLY;return;}
  p->announced=lp_g32(b)-12U;p->took=12;b+=12;n-=12U;
 }
 uint32_t left=p->announced-(p->took-12U);if(n>left)n=left;
 if(p->code==0x100cU){for(uint32_t i=0;i<n&&p->noteAt<LP_NOTE;i++)p->note[p->noteAt++]=b[i];}
 else if(p->put&&!p->putBad&&n){if(p->putAt+n>p->putSize||p->ops.write(p->ctx,p->put,p->putAt,b,n))p->putBad=1;else p->putAt+=n;}
 p->took+=n;p->bytes+=n;
 if(p->took-12U<p->announced)return;
 if(p->code==0x100cU)lp_offer(p);else lp_stored(p);
 p->state=LP_REPLY;
}
/* Opens the file and says which bytes go out.'''),
    (P, 'ignored */\n lp_cancel(p);p->commands++;\n', '''ignored */
 lp_shut(p);p->state=LP_IDLE;p->commands++; /* a song that was offered waits */
'''),
    (P, ' p->replyArgs=0;p->replyArg=0;p->state=LP_RUN;\n', ''' p->replyArgs=0;p->replyArg=0;p->state=LP_RUN;
 if(p->musicRoot&&p->session&&(p->code==0x100cU||p->code==0x100dU)){p->took=p->announced=p->noteAt=0;p->reply=LP_OK;p->state=LP_TAKE;}
'''),
    (P, '  case 0x1001:end=lp_device(o);break;\n', '''  case 0x1001:end=p->musicRoot?lp_device_mtp(o):lp_device(o);break;
  case 0x9801:if(!p->musicRoot){p->reply=LP_UNSUPPORTED;break;}end=lp_codes(o,lp_props,sizeof(lp_props)/2);break;
  case 0x9802:if(!p->musicRoot){p->reply=LP_UNSUPPORTED;break;}if(lp_kind(p->arg[0]))end=lp_describe_prop(o,p->arg[0]);else p->reply=LP_BAD_PROP;break;
  case 0x9803:if(!p->musicRoot){p->reply=LP_UNSUPPORTED;break;}end=lp_value(p,o,p->arg[0],p->arg[1]);break;
'''),
    (P, '   end=lp_p16(lp_p16(lp_p16(o,3),3),1);                       /* fixed', '''   if(p->musicRoot){
    uint64_t total=0,room=p->ops.room(p->ctx,&total);
    end=lp_p16(lp_p16(lp_p16(o,3),2),0);                      /* fixed memory, folders, files may come */
    end=lp_p32(lp_p32(end,(uint32_t)total),(uint32_t)(total>>32));end=lp_p32(lp_p32(end,(uint32_t)room),(uint32_t)(room>>32));
    end=lp_p32(end,0xffffffffU);end=lp_text(end,"HTC HD2");end=lp_text(end,"");break;
   }
   end=lp_p16(lp_p16(lp_p16(o,3),3),1);                       /* fixed'''),
    (P, '  if(p->replyArgs)(void)lp_p32(o,p->replyArg);\n',
     '  if(p->replyArgs)o=lp_p32(o,p->replyArg);\n  if(p->replyArgs>2U)(void)lp_p32(lp_p32(o,p->replyMore[0]),p->replyMore[1]);\n'),
    # ---------------------------------------------------------------- IOS6LeoPtp.h
    (K, ' * Files are only opened for reading, nothing here can change the disk.\n */\n',
     ' * Pictures are only opened for reading. leo_music (on unless 0): new songs of the PC are written into\n'
     ' * iTunes_Control/Music, see leo_ptp.h; nothing that is there is changed or deleted.\n */\n'),
    (K, 'extern vnode_t rootvnode;\n}\n', 'extern vnode_t rootvnode;\n#include <sys/mount.h>\n}\n'),
    (K, '#define PTP_ROOT "/private/var/mobile/Media/DCIM"\n',
     '#define PTP_ROOT "/private/var/mobile/Media/DCIM"\n#define PTP_MUSIC "/private/var/mobile/Media/iTunes_Control/Music"\n'),
    (K, 'PTP_RX=4096,PTP_LIST=4096,PTP_MEMORY=LP_CHUNK+2*4096 };', 'PTP_RX=16384,PTP_LIST=4096,PTP_MEMORY=LP_CHUNK+PTP_RX+4096 };'),
    (K, 'static void *ptp_grab(void *,uint32_t n){return IOMalloc(n);}\n', '''/* ---- songs from the PC ---- */
enum { PTP_KEEP_DISK=32*1024*1024,PTP_KEEP_PAGES=2048 }; /* never fill the volume, the write buffer or the memory */
/* Without permanent storage all of it stays in RAM: then the buffer and the free memory count, not the volume. */
static uint64_t ptp_room(void *,uint64_t *total)
{
 mount_t m=rootvnode?vnode_mount(rootvnode):0;unsigned pages=0;if(total)*total=0;
 if(!m||!ptpContext)return 0;
 (void)vfs_update_vfsstat(m,ptpContext,VFS_KERNEL_EVENT);
 struct vfsstatfs *s=vfs_statfs(m);uint64_t room=(uint64_t)s->f_bavail*s->f_bsize;
 if(total)*total=(uint64_t)s->f_blocks*s->f_bsize;
 room=room>PTP_KEEP_DISK?room-PTP_KEEP_DISK:0;
 int kind=ios7leo_root_room(&pages);if(kind==2)return room;
 if(kind!=1)return 0;
 unsigned memory=(vm_page_free_count+vm_page_inactive_count)/2U; /* the file cache holds a copy for a while */
 if(memory<pages)pages=memory;
 uint64_t ram=pages>PTP_KEEP_PAGES?(uint64_t)(pages-PTP_KEEP_PAGES)<<12:0;
 return ram<room?ram:room;
}
static void *ptp_create(void *,const char *path)
{
 vnode_t vp=0;struct vnode_attr va;struct lp_info v;
 if(!rootvnode||!ptpContext||vnode_open(path,FWRITE|O_CREAT|O_NOFOLLOW|O_NONBLOCK,0644,0,&vp,ptpContext))return 0;
 if(vnode_vtype(vp)!=VREG||ptp_attributes(vp,&v)||v.size){(void)vnode_close(vp,FWRITE,ptpContext);return 0;}
 bzero(&va,sizeof(va));VATTR_INIT(&va);VATTR_SET(&va,va_uid,501);VATTR_SET(&va,va_gid,501);VATTR_SET(&va,va_mode,0644);
 (void)vnode_setattr(vp,&va,ptpContext);
 vnode_put(vp);return vp;
}
static int ptp_write(void *,void *file,uint64_t at,const uint8_t *from,uint32_t n)
{
 vnode_t vp=(vnode_t)file;int left=(int)n;unsigned pages=0;
 if(vm_page_free_count+vm_page_inactive_count<PTP_KEEP_PAGES||(ios7leo_root_room(&pages)==1&&pages<PTP_KEEP_PAGES/2U))return -1;
 if(vnode_getwithref(vp))return -1;
 int e=vn_rdwr(UIO_WRITE,vp,(caddr_t)from,(int)n,(off_t)at,UIO_SYSSPACE,0,vfs_context_ucred(ptpContext),&left,vfs_context_proc(ptpContext));
 vnode_put(vp);return e||left?-1:0;
}
static int ptp_finish(void *,void *file,int good)
{
 vnode_t vp=(vnode_t)file;if(vnode_getwithref(vp))return -1;
 int e=0;
 if(good)e=VNOP_FSYNC(vp,MNT_WAIT,ptpContext);            /* now the room that is left is the real one */
 if(!good||e){struct vnode_attr va;bzero(&va,sizeof(va));VATTR_INIT(&va);VATTR_SET(&va,va_data_size,0);(void)vnode_setattr(vp,&va,ptpContext);}
 int c=vnode_close(vp,FWRITE,ptpContext);                 /* gives back the count of vnode_getwithref() too */
 return e?e:c;
}
static void *ptp_grab(void *,uint32_t n){return IOMalloc(n);}
'''),
    (K, 'ptp_close,ptp_grab,ptp_drop};\n bzero(p,sizeof(*p));p->ops=ops;p->root=PTP_ROOT;p->packet=512;\n',
     'ptp_close,ptp_grab,ptp_drop,ptp_create,ptp_write,ptp_finish,ptp_room};\n int music=1;(void)PE_parse_boot_argn("leo_music",&music,sizeof(music));\n'
     ' bzero(p,sizeof(*p));p->ops=ops;p->root=PTP_ROOT;p->musicRoot=music?PTP_MUSIC:0;p->packet=512;\n'),
    (K, '''   uint8_t b[64];UInt32 n=ptpRxCount;OSMemoryBarrier();
   for(''', '''   uint8_t b[64];UInt32 n=ptpRxCount;OSMemoryBarrier();
   const bool song=ptpCore->state==LP_TAKE;
   if(song)lp_data(ptpCore,(const uint8_t *)ptpVA+LP_CHUNK,n);
   else for('''),
    (K, '   if(n<=sizeof(b))lp_input(ptpCore,b,n); /*', '   if(!song&&n<=sizeof(b))lp_input(ptpCore,b,n); /*'),
    (P, ' if(!p->session||p->state!=LP_IDLE)return;\n', ' if(!p->session||p->state!=LP_IDLE||p->put)return;\n'),
    (K, 'photos on, read only\\n");', 'photos on, pictures read only, Music %s\\n",ptpCore->musicRoot?"takes songs":"off");'),
]

# ---- Settings page: hd2-settings\\common2\\make.py gets three more entries at the start of its EDITS, then "make.py source" and "build"
PANEL = [('\nEDITS = [\n', r"""
EDITS = [
    # songs\apply.py: folder Music on the PC. On = the folders exist, off = what came goes into the Music app
    (M, '\tcase KindTest: (void)Change(TestName(key), (unsigned)n, &_hd2Test); break;\n', '''	case KindTest:
		if (key == LEO_T_USB && n) {
			(void)mkdir("/var/mobile/Media/DCIM", 0755);
			(void)mkdir("/var/mobile/Media/Music", 0755);          /* our own Music app plays from here */
			(void)mkdir("/var/mobile/Media/iTunes_Control", 0755);
			(void)mkdir("/var/mobile/Media/iTunes_Control/Music", 0755);
		}
		(void)Change(TestName(key), (unsigned)n, &_hd2Test);
		if (key == LEO_T_USB && !n) {
			char *run[] = { (char *)"/usr/sbin/leo-music", 0 }, *with[] = { (char *)"PATH=/usr/bin:/bin:/usr/sbin:/sbin", (char *)"HOME=/var/mobile", 0 };
			pid_t pid = 0;
			(void)posix_spawn(&pid, run[0], 0, 0, run, with);
		}
		break;
'''),
    (M, '#include <notify.h>\n', '#include <notify.h>\n#include <spawn.h>\n#include <sys/stat.h>\n'),
    ('texts.py', "'USB_PHOTOS': ('Photos on the PC (Test)', '电脑读取照片（测试）', '電腦讀取照片（測試）', 'パソコンで写真を見る（テスト）'),",
     "'USB_PHOTOS': ('Photos and Music on PC (Test)', '电脑传照片和音乐（测试）', '電腦傳照片和音樂（測試）', '写真とミュージックをPCで（テスト）'),"),
    ('common_texts.py', "'USB_NOTE': ('Test function, may crash the phone. ", "'USB_NOTE': ('If the PC shows a folder Music, copy songs into it, turn this off, close the Music app in the app switcher and open it again. Test function, may crash the phone. "),
    ('common_texts.py', "'测试功能，可能会让手机死机。电脑", "'如果电脑上有 Music 文件夹，把歌曲复制进去，关闭此开关，再从多任务栏关掉音乐 App 并重新打开。测试功能，可能会让手机死机。电脑"),
    ('common_texts.py', "'測試功能，可能會讓手機當機。電腦", "'如果電腦上有 Music 檔案夾，把歌曲複製進去，關閉此開關，再從多工列關掉音樂 App 並重新開啟。測試功能，可能會讓手機當機。電腦"),
    ('common_texts.py', "'テスト機能です。本体が停止することがあります。パソコンとの", "'パソコンに Music フォルダが表示されたら、曲をコピーしてオフにし、App スイッチャーでミュージックを終了してから開き直してください。テスト機能です。本体が停止することがあります。パソコンとの"),
""")]
