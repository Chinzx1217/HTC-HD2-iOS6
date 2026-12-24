#include "runtime_abi.h"
extern int main(void);
extern void exit(int) __attribute__((noreturn));
void leo_dhcp_start(void){exit(main());}
