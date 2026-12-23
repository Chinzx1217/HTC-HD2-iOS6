#include "IOS6LeoWiFiNetwork.h"
#include <IOKit/IOLib.h>
#include <IOKit/IOCommandGate.h>
#include <IOKit/IOWorkLoop.h>
#include <IOKit/network/IOEthernetController.h>
#include <IOKit/network/IOEthernetInterface.h>
#include <IOKit/network/IOGatedOutputQueue.h>
#include <IOKit/network/IONetworkMedium.h>
#include <sys/kpi_mbuf.h>

class IOS6LeoWiFiNetwork : public IOEthernetController {
 OSDeclareDefaultStructors(IOS6LeoWiFiNetwork)
 LeoWiFiNetworkBackend backend;void *context;
 IOWorkLoop *networkLoop;IONetworkInterface *interface;
 IONetworkMedium *medium;IOEthernetAddress address;
 bool baseStarted,enabled,physical,quiescing,backendConfigured;
 uint8_t transmitFrame[LEO_WIFI_NETWORK_MAX_FRAME];
 static IOReturn receiveAction(OSObject *owner,void *data,void *length,void *,void *) {
  IOS6LeoWiFiNetwork *s=OSDynamicCast(IOS6LeoWiFiNetwork,owner);
  return s?s->receiveGated((const uint8_t *)data,(uint32_t)(uintptr_t)length):kIOReturnBadArgument;
 }
 static IOReturn linkAction(OSObject *owner,void *up,void *,void *,void *) {
  IOS6LeoWiFiNetwork *s=OSDynamicCast(IOS6LeoWiFiNetwork,owner);if(!s)return kIOReturnBadArgument;
  if(s->quiescing||!s->enabled)return kIOReturnNotReady;
  s->physical=up!=0;s->setLinkStatus(kIONetworkLinkValid|(s->physical?kIONetworkLinkActive:0),
   s->physical?s->medium:0);
  if(s->physical)s->getOutputQueue()->service(IOBasicOutputQueue::kServiceAsync);
  return kIOReturnSuccess;
 }
 static IOReturn creditAction(OSObject *owner,void *,void *,void *,void *) {
  IOS6LeoWiFiNetwork *s=OSDynamicCast(IOS6LeoWiFiNetwork,owner);
  if(!s||s->quiescing||!s->enabled||!s->physical)return kIOReturnNotReady;
  s->getOutputQueue()->service(IOBasicOutputQueue::kServiceAsync);return kIOReturnSuccess;
 }
 static IOReturn quiesceAction(OSObject *owner,void *,void *,void *,void *) {
  IOS6LeoWiFiNetwork *s=OSDynamicCast(IOS6LeoWiFiNetwork,owner);if(!s)return kIOReturnBadArgument;
  s->quiescing=true;return s->disable(s->interface);
 }
 IOReturn receiveGated(const uint8_t *frame,uint32_t bytes) {
  if(!enabled||!physical||quiescing||!interface)return kIOReturnNotReady;
  if(!leo_wifi_network_frame_valid(frame,bytes))return kIOReturnBadArgument;
  mbuf_t packet=allocatePacket(bytes);if(!packet)return kIOReturnNoMemory;
  if(mbuf_copyback(packet,0,bytes,frame,MBUF_DONTWAIT)){freePacket(packet);return kIOReturnNoMemory;}
  /* inputPacket takes ownership even when the stack drops the packet. */
  interface->inputPacket(packet,bytes,0);return kIOReturnSuccess;
 }
public:
 virtual bool init(OSDictionary *properties=0) {
  bzero(&backend,sizeof(backend));context=0;networkLoop=0;interface=0;medium=0;
  bzero(&address,sizeof(address));baseStarted=enabled=physical=backendConfigured=false;quiescing=true;
  return IOEthernetController::init(properties);
 }
 bool configure(const LeoWiFiNetworkBackend *ops,void *ctx) {
  if(!ops||ops->version!=LEO_WIFI_NETWORK_BACKEND_VERSION||!ops->ready||
   !ops->enable||!ops->disable||!ops->transmit)return false;
  uint8_t mac[6]={0};if(!ops->ready(ctx,mac)||!leo_wifi_network_mac_valid(mac))return false;
  backend=*ops;context=ctx;bcopy(mac,address.bytes,6);backendConfigured=true;return true;
 }
 virtual bool createWorkLoop() {networkLoop=IOWorkLoop::workLoop();return networkLoop!=0;}
 virtual IOWorkLoop *getWorkLoop() const {return networkLoop;}
 virtual IOOutputQueue *createOutputQueue() {
  /* Zero capacity until BSD enables the interface. The family owns this queue. */
  return IOGatedOutputQueue::withTarget(this,getWorkLoop(),0);
 }
 virtual bool start(IOService *provider) {
  if(!backendConfigured)return false;
  uint8_t mac[6]={0};if(!backend.ready(context,mac)||bcmp(mac,address.bytes,6))return false;
  if(!IOEthernetController::start(provider))return false;baseStarted=true;
  if(!getOutputQueue()||!getCommandGate())return false;
  OSDictionary *media=OSDictionary::withCapacity(1);if(!media)return false;
  /* Zero speed is unknown: do not invent a PHY rate for the WLAN backend. */
  medium=IONetworkMedium::medium(kIOMediumEthernetAuto,0);
  bool ok=medium&&IONetworkMedium::addMedium(media,medium)&&publishMediumDictionary(media);
  media->release();if(!ok||!setCurrentMedium(medium))return false;
  setName("IOS6LeoWiFiEthernet");setProperty("TransportFraming","Ethernet");
  setLinkStatus(0);quiescing=false;
  /* Matching/ifnet registration starts only after ready and MAC checks. */
  return attachInterface(&interface,true);
 }
 virtual IOReturn getHardwareAddress(IOEthernetAddress *mac) {
  if(!mac||!backendConfigured)return kIOReturnNotReady;*mac=address;return kIOReturnSuccess;
 }
 virtual IOReturn getPacketFilters(UInt32 *filters) const {
  if(!filters)return kIOReturnBadArgument;
  /* No claim of multicast/promiscuous until actual backend support exists. */
  *filters=kIOPacketFilterUnicast|kIOPacketFilterBroadcast;return kIOReturnSuccess;
 }
 virtual IOReturn setMulticastMode(bool) {return kIOReturnUnsupported;}
 virtual IOReturn setMulticastList(IOEthernetAddress *,UInt32) {return kIOReturnUnsupported;}
 virtual IOReturn setPromiscuousMode(bool) {return kIOReturnUnsupported;}
 virtual IOReturn selectMedium(const IONetworkMedium *m) {
  return m==medium&&setCurrentMedium(m)?kIOReturnSuccess:kIOReturnUnsupported;
 }
 virtual IOReturn enable(IONetworkInterface *client) {
  if(client!=interface||quiescing)return kIOReturnNotReady;
  if(enabled)return kIOReturnSuccess;
  uint8_t mac[6]={0};if(!backend.ready(context,mac)||bcmp(mac,address.bytes,6))return kIOReturnNotReady;
  if(backend.enable(context)){backend.disable(context);return kIOReturnIOError;}
  enabled=true;physical=false;setLinkStatus(0);
  IOOutputQueue *queue=getOutputQueue();
  if(!queue->setCapacity(64)||!queue->start()){
   enabled=false;queue->stop();queue->setCapacity(0);queue->flush();backend.disable(context);
   return kIOReturnNoResources;
  }
  return kIOReturnSuccess;
 }
 virtual IOReturn disable(IONetworkInterface *client) {
  if(interface&&client!=interface)return kIOReturnBadArgument;
  bool wasEnabled=enabled;enabled=false;physical=false;
  IOOutputQueue *queue=getOutputQueue();
  if(queue){queue->stop();queue->setCapacity(0);queue->flush();}
  setLinkStatus(0);
  /* Never from outputPacket. Owner must avoid callback/backend lock inversion. */
  if(wasEnabled)backend.disable(context);
  return kIOReturnSuccess;
 }
 virtual UInt32 outputPacket(mbuf_t packet,void *) {
  if(!packet)return kIOReturnOutputDropped;
  if(!enabled||quiescing){freePacket(packet);return kIOReturnOutputDropped;}
  if(!physical)return kIOReturnOutputStall; /* queue retains the SAME mbuf */
  size_t bytes=mbuf_pkthdr_len(packet);
  if(bytes>LEO_WIFI_NETWORK_MAX_FRAME||bytes<LEO_WIFI_NETWORK_MIN_FRAME||
   mbuf_copydata(packet,0,bytes,transmitFrame)){
   freePacket(packet);return kIOReturnOutputDropped;
  }
  int result=backend.transmit(context,transmitFrame,(uint32_t)bytes);
  if(result==LEO_WIFI_TX_RETRY)return kIOReturnOutputStall; /* no free on retry */
  freePacket(packet); /* backend copied accepted bytes; errors drop once */
  return result==LEO_WIFI_TX_ACCEPTED?kIOReturnOutputSuccess:kIOReturnOutputDropped;
 }
 bool receive(const uint8_t *data,uint32_t bytes) {
  IOCommandGate *gate=getCommandGate();return gate&&
   gate->runAction(receiveAction,(void *)data,(void *)(uintptr_t)bytes)==kIOReturnSuccess;
 }
 void link(bool active) {
  IOCommandGate *gate=getCommandGate();if(gate)gate->runAction(linkAction,(void *)(uintptr_t)(active?1:0));
 }
 void txReady() {IOCommandGate *gate=getCommandGate();if(gate)gate->runAction(creditAction);}
 void quiesce() {IOCommandGate *gate=getCommandGate();if(gate)gate->runAction(quiesceAction);else quiescing=true;}
 virtual void stop(IOService *provider) {
  if(baseStarted){
   quiesce();if(interface){detachInterface(interface,true);interface->release();interface=0;}
   IOEthernetController::stop(provider);baseStarted=false;
  }
 }
 virtual void free() {
  if(medium){medium->release();medium=0;}
  IOEthernetController::free();
  if(networkLoop){networkLoop->release();networkLoop=0;}
 }
};
OSDefineMetaClassAndStructors(IOS6LeoWiFiNetwork,IOEthernetController)

extern "C" LeoWiFiNetworkHandle *leo_wifi_network_start(void *provider,
 const LeoWiFiNetworkBackend *ops,void *context) {
 if(!provider)return 0;IOS6LeoWiFiNetwork *s=new IOS6LeoWiFiNetwork;if(!s)return 0;
 if(!s->init()||!s->configure(ops,context)){s->release();return 0;}
 IOService *p=(IOService *)provider;if(!s->attach(p)){s->release();return 0;}
 if(!s->start(p)){s->stop(p);s->detach(p);s->release();return 0;}
 s->registerService();return (LeoWiFiNetworkHandle *)s;
}
extern "C" void leo_wifi_network_stop(LeoWiFiNetworkHandle *handle) {
 IOS6LeoWiFiNetwork *s=(IOS6LeoWiFiNetwork *)handle;if(!s)return;
 IOService *provider=s->getProvider();s->stop(provider);s->detach(provider);s->release();
}
extern "C" bool leo_wifi_network_receive_ethernet(LeoWiFiNetworkHandle *handle,const uint8_t *data,uint32_t bytes) {
 return handle&&((IOS6LeoWiFiNetwork *)handle)->receive(data,bytes);
}
extern "C" void leo_wifi_network_physical_link(LeoWiFiNetworkHandle *handle,bool active) {
 if(handle)((IOS6LeoWiFiNetwork *)handle)->link(active);
}
extern "C" void leo_wifi_network_tx_ready(LeoWiFiNetworkHandle *handle) {
 if(handle)((IOS6LeoWiFiNetwork *)handle)->txReady();
}
