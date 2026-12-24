/* /dev/cu.leogps: a serial line that only talks. Included at the end of IOS6LeoBluetooth.cpp
 * for its BSD headers; shares nothing else with Bluetooth. The device is made by the worker of
 * IOS6LeoGPS.h, so without leo_gps=1 it does not exist. Apple's CLDataSourceSerial wants a
 * real tty (tcgetattr, TIOCEXCL, tcsetattr, select, read). What is written to it is dropped.
 * Mode 0600 root: other programs get the location only through locationd and its question. */
extern "C" void ios6leo_gps_node_open(bool open);
static struct tty *gpsTty;static int gpsTtyMajor=-1;
enum{GPS_TTY_LIMIT=600};

static void gps_tty_start(struct tty *tp){ttyflush(tp,FWRITE);}      /* t_oproc: nothing goes to the receiver */
static int gps_tty_param(struct tty *tp,struct termios *t){tp->t_ispeed=t->c_ispeed;tp->t_ospeed=t->c_ospeed;tp->t_cflag=t->c_cflag;return 0;}
static int gps_tty_open(dev_t dev,int,int,struct proc *p){
 struct tty *tp=gpsTty;int error;if(minor(dev)||!tp)return ENXIO;
 tty_lock(tp);
 tp->t_oproc=gps_tty_start;tp->t_param=gps_tty_param;tp->t_dev=dev;
 if(!(tp->t_state&TS_ISOPEN)){
  tp->t_iflag=0;tp->t_oflag=0;tp->t_lflag=0;tp->t_cflag=CREAD|CS8|CLOCAL;
  tp->t_ispeed=tp->t_ospeed=B115200;termioschars(&tp->t_termios);tp->t_cc[VMIN]=1;tp->t_cc[VTIME]=0;ttsetwater(tp);
 }else if((tp->t_state&TS_XCLUDE)&&proc_suser(p)){tty_unlock(tp);return EBUSY;}
 tp->t_state|=TS_CARR_ON;
 error=(*linesw[tp->t_line].l_open)(dev,tp);
 tty_unlock(tp);
 if(!error)ios6leo_gps_node_open(true);
 return error;
}
static int gps_tty_close(dev_t dev,int flag,int,struct proc *){ /* last close, also when the program is killed */
 struct tty *tp=gpsTty;if(minor(dev)||!tp)return ENXIO;
 ios6leo_gps_node_open(false);
 tty_lock(tp);ttyflush(tp,FREAD|FWRITE);int error=(*linesw[tp->t_line].l_close)(tp,flag);(void)ttyclose(tp);tty_unlock(tp);
 return error;
}
static int gps_tty_read(dev_t,struct uio *uio,int ioflag){
 struct tty *tp=gpsTty;tty_lock(tp);int error=(*linesw[tp->t_line].l_read)(tp,uio,ioflag);tty_unlock(tp);return error;
}
static int gps_tty_write(dev_t,struct uio *uio,int){uio_setresid(uio,0);return 0;}
static int gps_tty_select(dev_t,int which,void *wql,struct proc *p){
 struct tty *tp=gpsTty;tty_lock(tp);int result=ttyselect(tp,which,wql,p);tty_unlock(tp);return result;
}
static int gps_tty_stop(struct tty *,int){return 0;}
static int gps_tty_ioctl(dev_t,u_long cmd,caddr_t data,int flag,struct proc *p){
 struct tty *tp=gpsTty;int error=0;
 tty_lock(tp);
 switch(cmd){
 case TIOCMGET:*(int *)data=TIOCM_LE|TIOCM_DTR|TIOCM_RTS|TIOCM_CTS|TIOCM_CAR|TIOCM_DSR;break;
 case TIOCMSET:case TIOCMBIS:case TIOCMBIC:case TIOCSDTR:case TIOCCDTR:case TIOCSBRK:case TIOCCBRK:break;
 default:
  error=(*linesw[tp->t_line].l_ioctl)(tp,cmd,data,flag,p);
  if(error==ENOTTY)error=ttioctl_locked(tp,cmd,data,flag,p);
 }
 tty_unlock(tp);
 return error;
}
static struct cdevsw gpsTtySwitch={gps_tty_open,gps_tty_close,gps_tty_read,gps_tty_write,gps_tty_ioctl,gps_tty_stop,eno_reset,0,
 gps_tty_select,eno_mmap,eno_strat,0,0,D_TTY};

/* Once, after BSD is up. */
extern "C" bool ios6leo_gps_node_make(void){
 if(gpsTty)return true;
 struct tty *tp=ttymalloc();if(!tp)return false;
 gpsTtyMajor=cdevsw_add(-1,&gpsTtySwitch);if(gpsTtyMajor<0)return false;
 (void)cdevsw_setkqueueok(gpsTtyMajor,&gpsTtySwitch,0);
 tp->t_dev=makedev(gpsTtyMajor,0);gpsTty=tp;
 return devfs_make_node(makedev(gpsTtyMajor,0),DEVFS_CHAR,UID_ROOT,GID_WHEEL,0600,"cu.leogps")!=0;
}
/* All or nothing: a reader that is behind gets no old positions. */
extern "C" bool ios6leo_gps_node_feed(const char *text,unsigned n){
 struct tty *tp=gpsTty;bool ok=false;if(!tp)return false;
 tty_lock(tp);
 if((tp->t_state&TS_ISOPEN)&&tp->t_rawq.c_cc+tp->t_canq.c_cc+(int)n<=GPS_TTY_LIMIT){
  for(unsigned i=0;i<n;i++)(void)(*linesw[tp->t_line].l_rint)((uint8_t)text[i],tp);
  ok=true;
 }
 tty_unlock(tp);
 return ok;
}
