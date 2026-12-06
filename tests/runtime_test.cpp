#include "fakes/runtime_environment.h"
#include "../mqtt_runtime.h"
#include <iostream>

int main() {
    mqttLedBegin();
    mqttRuntimeBegin();
    assert(wiFiClient.timeout==1000 && client.socketTimeout==1);
    advance(2100);
    assert(gpio.size()==2); // offline, without running the main loop
#ifdef MQTT_MDNS_DISCOVERY_ENABLED
    mqttRuntimeTick();
    assert(client.attempts==0 && MDNS.installs==1);
    advance(50);
    MDNS.answer("first._mqtt._tcp.local",0,1883);
    mqttRuntimeTick();
    assert(client.attempts==0);
    MDNS.answer("first._mqtt._tcp.local",20,1884);
#else
    // Manual mode should attempt immediately.
#endif
    mqttLedSetPwmError(true); // connection LED has priority even over a PWM error
    client.stall=1000;
    gpio.clear();
    mqttRuntimeTick();
    assert(mqttRuntimeReady() && client.attempts==1);
    assert(gpio.size()>=3); // SDK timer progresses during the blocking connect stub
    assert(gpio[1].first-gpio[0].first==300);
    assert(gpio[2].first-gpio[1].first==300);
#ifdef MQTT_AUTH_ENABLED
    assert(client.authCalls==1 && client.user=="device" && client.password.empty());
#else
    assert(client.authCalls==0);
#endif
#ifdef MQTT_MDNS_DISCOVERY_ENABLED
    assert(client.address==20 && client.port==1884);
    MDNS.answer("other._mqtt._tcp.local",21,1885);
    mqttRuntimeTick();
    assert(client.attempts==1 && client.address==20); // no healthy preemption
    MDNS.answer("first._mqtt._tcp.local",20,1884,false,MDNSResponder::AnswerType::ServiceDomain);
    assert(mqttRuntimeReady()); // goodbye never tears down a healthy session
#else
#ifdef LEGACY_CONFIG
    assert(client.port==1883);
#else
    assert(client.port==2883);
#endif
#endif
    WiFi.state=0;
    mqttRuntimeTick();
    assert(!mqttRuntimeReady());
    mqttLedSetPwmError(true);
    gpio.clear();advance(2200);
    assert(gpio.size()==2); // PWM cannot force normal LED offline
    WiFi.state=WL_CONNECTED;WiFi.ip=IPAddress(11);client.stall=1000;
    client.connectResult=false;
    mqttRuntimeTick();
#ifdef MQTT_MDNS_DISCOVERY_ENABLED
    assert(MDNS.removes==1 && MDNS.installs==2);
    MDNS.oldCallbacks[0]({"stale._mqtt._tcp.local",99,1883},MDNSResponder::AnswerType::IP4Address,true);
    mqttRuntimeTick();
    assert(client.attempts==1); // stale generation ignored
    MQTT_MDNS_SERVICE_INSTANCE="chosen.with.dot";
    MDNS.answer("wrong._mqtt._tcp.local",22,1883);
    MDNS.answer("chosen.with.dot._mqtt._tcp.local",23,1886);
    mqttRuntimeTick();
    assert(client.attempts==2 && client.address==23 && client.port==1886);
#else
    assert(client.attempts==2);
#endif
    assert(!mqttRuntimeReady());
    int failedAttempts=client.attempts;
    mqttRuntimeTick();
    assert(client.attempts==failedAttempts);
    advance(1100);
    client.connectResult=true;client.subscribeResult=false;
    mqttRuntimeTick();
    assert(!mqttRuntimeReady()); // connect success alone must not stop blinking
    gpio.clear(); advance(1000); assert(gpio.size()==1);
    client.subscribeResult=true;
    advance(2200);mqttRuntimeTick();
    assert(mqttRuntimeReady());
    assert(WiFi.begins==0); // broker failure does not reconfigure WiFi
#ifdef MQTT_MDNS_DISCOVERY_ENABLED
    // Rebuild the query after a network change, then prove no-answer and install failures retry.
    WiFi.ip=IPAddress(12);mqttRuntimeTick();
    advance(2000);mqttRuntimeTick();
    int previous=MDNS.installs;
    advance(1100);MDNS.installOk=false;mqttRuntimeTick();
    assert(MDNS.installs==previous+1);
    advance(2200);MDNS.installOk=true;mqttRuntimeTick();
    assert(MDNS.installs==previous+2);
    MQTT_MDNS_SERVICE_INSTANCE="";
    MDNS.answer("first._mqtt._tcp.local",30,1883);
    MDNS.answer("second._mqtt._tcp.local",31,1883);
    client.connectResult=false;mqttRuntimeTick();
    assert(client.address==30);
    client.connectResult=true;mqttRuntimeTick();
    assert(mqttRuntimeReady() && client.address==31); // failed candidate doesn't block another
    // Endpoint removal during a yielding connection must not back off its replacement.
    client.up=false;advance(1100);
    MDNS.answer("second._mqtt._tcp.local",31,1883,false,MDNSResponder::AnswerType::ServiceDomain);
    MDNS.answer("first._mqtt._tcp.local",32,1887);
    client.connectResult=false;
    client.duringConnect=[] {MDNS.answer("first._mqtt._tcp.local",33,1888);};
    mqttRuntimeTick();
    client.duringConnect={};client.connectResult=true;
    mqttRuntimeTick();
    assert(mqttRuntimeReady() && client.address==33 && client.port==1888);
#endif
    std::cout << "runtime: mode/auth/recovery/LED behavior checks passed\n";
}
