#include "fakes/provisioning/environment.h"
#include <iostream>
constexpr unsigned SOFTAP_IF=1;
#include <lwip/igmp.h>
#define MQTT_MDNS_DISCOVERY_ENABLED
#include "../wifi_provisioning_runtime.h"
static unsigned unsafeTransmits=0;
static void igmpTimer(){for(auto* n=netif_list;n;n=n->next)for(auto* g=n->groups;g;g=g->next)if(g->use && g->timer && --g->timer==0 && n->num==1 && !WiFi.ap)++unsafeTransmits;}
int main(){
 ip4_addr_t mdns{};IP4_ADDR(&mdns,224,0,0,251);
 igmp_group stationGroup{nullptr,mdns,1,1},apGroup{nullptr,mdns,2,1};netif station{nullptr,0,&stationGroup},ap{&station,SOFTAP_IF,&apGroup};netif_list=&ap;
 provisioningBegin();provisioningProcess();assert(WiFi.ap);
 provisioning_runtime::closePortal();igmpTimer();
 assert(unsafeTransmits==0);assert(stationGroup.use==1);assert(apGroup.use==0);
 provisioning_runtime::openPortal();assert(WiFi.ap);apGroup.use=1;apGroup.timer=1;
 provisioning_runtime::closePortal();igmpTimer();assert(unsafeTransmits==0 && apGroup.use==0 && stationGroup.use==1);
 provisioning_runtime::openPortal();provisioning_runtime::closePortal();assert(stationGroup.use==1);
 std::cout<<"wifi mDNS: AP membership teardown and station preservation passed\n";
}
