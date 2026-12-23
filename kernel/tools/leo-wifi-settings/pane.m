#include "NativeInterfaces.h"
#include "Runtime.h"
#include "model.h"
/* Status-only integration: no IORegistry writes, userclient commands, CFG
 * contents, private credentials or SDIO on the Preferences main thread. */
static CFTypeRef property(leo_u32 service,const char *name){
 CFStringRef key=CFStringCreateWithCString(0,name,LEO_CF_ASCII);if(!key)return 0;
 CFTypeRef value=IORegistryEntryCreateCFProperty(service,key,0,0);CFRelease(key);return value;
}
static int boolean_property(leo_u32 service,const char *name,int missing){
 CFTypeRef v=property(service,name);int result=v&&CFGetTypeID(v)==CFBooleanGetTypeID()?CFBooleanGetValue(v):missing;if(v)CFRelease(v);return result;
}
static int configuration_result(leo_u32 service,int *out){
 CFTypeRef v=property(service,"ConfigurationResult");leo_i64 n=0;
 int valid=v&&CFGetTypeID(v)==CFNumberGetTypeID()&&!CFNumberIsFloatType(v)&&CFNumberGetValue(v,LEO_CF_SINT64,&n)&&n>=-2&&n<=1;
 if(v)CFRelease(v);if(valid)*out=(int)n;return valid;
}
static int network(leo_u32 service,LeoDHCPConfiguration *out){
 LeoDHCPKeys k={0};k.version=(CFStringRef)@"Version";k.ready=(CFStringRef)@"Ready";k.qualified=(CFStringRef)@"AssociationQualified";k.name=(CFStringRef)@"InterfaceName";k.generation=(CFStringRef)@"Generation";
 CFTypeRef value=property(service,"NetworkConfiguration");int valid=leo_dhcp_parse(value,&k,out);if(value)CFRelease(value);return valid;
}
static void read_state(struct LeoWiFiUIState *out,char name[5],char ip[16]){
 *out=(struct LeoWiFiUIState){0};for(unsigned i=0;i<5;i++)name[i]=0;for(unsigned i=0;i<16;i++)ip[i]=0;
 CFMutableDictionaryRef match=IOServiceMatching("IOS6LeoWiFiController");if(!match)return;
 leo_u32 service=IOServiceGetMatchingService(0,match);if(!service)return;
 out->available=1;out->config_known=configuration_result(service,&out->config_result);
 out->stopped=boolean_property(service,"WorkerStopped",1);out->firmware=boolean_property(service,"FirmwareSessionReady",0);out->native=boolean_property(service,"NativeInterfaceReady",0);
 LeoDHCPConfiguration first={0},last={0};int valid=network(service,&first);out->eligible=valid&&first.eligible&&out->config_known&&!out->config_result&&!out->stopped&&out->firmware&&out->native;
 if(valid)for(unsigned i=0;i<5;i++)name[i]=first.name[i];
 if(out->eligible){
  struct LeoIfaddrs *list=0;
  if(!getifaddrs(&list)){
   for(struct LeoIfaddrs *item=list;item;item=item->next){
    if(!item->name||strcmp(item->name,first.name)||!(item->flags&1U)||!item->address||item->address->family!=2||item->address->length<16)continue;
    const unsigned char *address=(const unsigned char*)item->address+4;
    int kind=leo_wifi_ui_ipv4_kind(address);if(!kind)continue;
    out->ipv4_kind=kind;(void)snprintf(ip,16,"%u.%u.%u.%u",(unsigned)address[0],(unsigned)address[1],(unsigned)address[2],(unsigned)address[3]);break;
   }
   if(list)freeifaddrs(list);
  }
  /* Never carry an address into a changed association generation. */
  if(!network(service,&last)||!leo_wifi_ui_same_link(&first,&last)){out->eligible=0;out->ipv4_kind=0;ip[0]=0;name[0]=0;}
 }
 IOObjectRelease(service);
}
@interface HD2WiFiController:PSListController {
 NSArray *_hd2Specifiers;BOOL _hd2Publishing;
 struct LeoWiFiUIState _hd2State;char _hd2Name[5],_hd2Address[16];
}
@end
@implementation HD2WiFiController
- (id)specifiers {
 if(!_hd2Specifiers){read_state(&_hd2State,_hd2Name,_hd2Address);_hd2Specifiers=[[self loadSpecifiersFromPlistName:@"Root" target:self]retain];}
 if(!_hd2Publishing){_hd2Publishing=YES;[super setSpecifiers:_hd2Specifiers];_hd2Publishing=NO;}
 return _hd2Specifiers;
}
- (void)viewWillAppear:(BOOL)animated{[super viewWillAppear:animated];[self setTitle:@"Wi-Fi HD2"];[self refresh:nil];}
- (void)refresh:(id)sender{(void)sender;read_state(&_hd2State,_hd2Name,_hd2Address);[self reloadSpecifiers];}
- (id)readStatus:(id)specifier{
 (void)specifier;static const char *texts[]={"Unavailable","Starting","No configuration","Invalid configuration","Initialization failed","Not associated","Waiting for IP","IP assigned","Link-local IP"};
 int state=leo_wifi_ui_status(&_hd2State);return [NSString stringWithUTF8String:texts[state]];
}
- (id)readInterface:(id)specifier{(void)specifier;return _hd2Name[0]?[NSString stringWithUTF8String:_hd2Name]:@"Not available";}
- (id)readAddress:(id)specifier{(void)specifier;return _hd2Address[0]?[NSString stringWithUTF8String:_hd2Address]:@"Not assigned";}
- (void)dealloc{[_hd2Specifiers release];[super dealloc];}
@end
