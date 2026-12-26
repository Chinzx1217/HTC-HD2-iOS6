#ifndef IOS6_LEO_TORCH_H
#define IOS6_LEO_TORCH_H
/* HTC HD2 camera LED as a flashlight (IOS6LeoTorch.cpp). */
class IOService;
void ios6leo_register_torch(IOService *platform);
void ios6leo_torch_tick(void);                                /* once a second, thread context */
void ios6leo_torch_gauge(bool valid,uint32_t millivolts);     /* after each battery reading */
extern "C" {
void ios6leo_torch_kill(void);                                /* any context, also panic; no light until the next boot */
void ios6leo_torch_command(int level,char *out,unsigned cap); /* 0 off, 1..3; below 0: only report */
}
#endif
