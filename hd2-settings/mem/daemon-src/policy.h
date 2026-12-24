#ifndef LEO_WIFI_DHCP_POLICY_H
#define LEO_WIFI_DHCP_POLICY_H
#include "cf_abi.h"
#define LEO_DHCP_MAX_ATTEMPTS 5U
typedef struct {
 CFStringRef property,version,ready,qualified,name,generation;
} LeoDHCPKeys;
typedef struct {
 leo_bool eligible;
 leo_u64 generation;
 char name[5]; /* en0..en15 + NUL */
} LeoDHCPConfiguration;
typedef struct {
 LeoDHCPConfiguration target,child_target;
 leo_bool eligible,child,request_completed;
 unsigned attempts;
 leo_u64 due;
} LeoDHCPPolicy;
enum LeoDHCPAction { LEO_DHCP_NONE,LEO_DHCP_SPAWN,LEO_DHCP_CANCEL };
leo_bool leo_dhcp_name_valid(const char *);
leo_bool leo_dhcp_parse(CFTypeRef,const LeoDHCPKeys *,LeoDHCPConfiguration *);
enum LeoDHCPAction leo_dhcp_update(LeoDHCPPolicy *,const LeoDHCPConfiguration *,leo_u64 now);
void leo_dhcp_renew(LeoDHCPPolicy *,leo_u64 now);
void leo_dhcp_child_finished(LeoDHCPPolicy *,leo_u64 now,leo_bool command_exited_zero);
#endif
