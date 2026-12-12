#include "fakes/runtime_environment.h"
#include "../mqtt_runtime.h"
#include <iostream>
int main(int argc,char** argv) {
 assert(argc==2);
 std::string scenario=argv[1];
 mqttLedBegin();mqttRuntimeBegin();mqttRuntimeTick();
 if(scenario=="explicit-switch") {
   MDNS.answer("one._mqtt._tcp.local",20,1883);mqttRuntimeTick();assert(mqttRuntimeReady());
   mqttRuntimeNetworkChanged();assert(!mqttRuntimeReady());
   mqttRuntimeTick();assert(MDNS.removes==1 && client.attempts==1);
 } else if(scenario=="srv-change" || scenario=="zero-port") {
   MDNS.answer("one._mqtt._tcp.local",20,1883);
   MDNS.answer("one._mqtt._tcp.local",20,scenario=="zero-port"?0:1884,true,MDNSResponder::AnswerType::HostDomainAndPort);
   mqttRuntimeTick();
   assert(client.attempts==0); // old A must not pair with a new SRV
   if(scenario=="srv-change") {
     mqttRuntimeTick();
     MDNS.answer("one._mqtt._tcp.local",0,1884,true,MDNSResponder::AnswerType::HostDomainAndPort);
     mqttRuntimeTick();assert(client.attempts==0);
     MDNS.answer("one._mqtt._tcp.local",21,1884);
     mqttRuntimeTick();assert(mqttRuntimeReady() && client.address==21 && client.port==1884);
   }
 } else if(scenario=="remaining-address" || scenario=="removed-backup") {
   MDNS.answer("one._mqtt._tcp.local",20,1883);
   // Core removes the expired A before callback, leaving the remaining address available.
   const uint32_t remaining=scenario=="remaining-address"?21:20;
   MDNS.answer("one._mqtt._tcp.local",remaining,1883,false,MDNSResponder::AnswerType::IP4Address);
   mqttRuntimeTick();assert(mqttRuntimeReady() && client.address==remaining);
 } else if(scenario=="same-ip") {
   MDNS.answer("one._mqtt._tcp.local",20,1883);mqttRuntimeTick();assert(mqttRuntimeReady());
   WiFi.emitDisconnect(); // restored to the same IP before the next sample
   client.up=false;mqttRuntimeTick();
   assert(client.attempts==1 && !mqttRuntimeReady() && MDNS.removes==1);
 } else if(scenario=="same-ip-during-connect") {
   MDNS.answer("one._mqtt._tcp.local",20,1883);
   client.duringConnect=[] {WiFi.emitDisconnect();};
   mqttRuntimeTick();
   assert(!mqttRuntimeReady() && client.subscriptions==0 && MDNS.removes==1);
 } else if(scenario=="rapid-failures-led") {
   for(int i=0;i<4;++i)MDNS.answer(std::to_string(i)+"._mqtt._tcp.local",20+i,1883);
   client.connectResult=false;client.stall=240;
   while(clockMs<2700) {mqttRuntimeTick();advance(10);}
   assert(gpio.size()>=2 && gpio.front().first<=1010);
   for(size_t i=1;i<gpio.size();++i)assert(gpio[i].first-gpio[i-1].first<=1010);
   assert(clockMs-gpio.back().first<=1010);
 } else if(scenario=="success-resets-retry") {
   MDNS.answer("one._mqtt._tcp.local",20,1883);client.connectResult=false;
   for(int i=0;i<8;++i) {mqttRuntimeTick();advance(31000);}
   client.connectResult=true;mqttRuntimeTick();assert(mqttRuntimeReady());
   int attempts=client.attempts;
   client.up=false;mqttRuntimeTick();advance(1100);mqttRuntimeTick();
   assert(mqttRuntimeReady() && client.attempts==attempts+1);
 } else assert(false);
 std::cout << "regression: " << scenario << " passed\n";
}
