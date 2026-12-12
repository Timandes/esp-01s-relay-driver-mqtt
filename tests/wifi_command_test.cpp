#include "fakes/provisioning/environment.h"
#include <ArduinoJson.h>
#define HOME_ASSISTANT_MQTT_DISCOVER_ENABLED
const char* HOME_ASSISTANT_TOPIC_PREFIX="homeassistant";
const char* HOME_ASSISTANT_DEVICE_IDENTIFIER="device001";
const char* HOME_ASSISTANT_DEVICE_NAME="Device 001";
struct Client {
    unsigned int capacity=512;int publications=0;std::string topic,body;bool retained=true;
    unsigned int getBufferSize(){return capacity;}
    bool publish(const char* t,const char* b,bool retain){++publications;topic=t;body=b;retained=retain;return true;}
} client;
#include "../wifi_provisioning_runtime.h"
#include <iostream>
static bool command(const char* topic,const std::string& payload){return provisioningHandleMqttCommand(topic,reinterpret_cast<const byte*>(payload.data()),payload.size());}
int main(){
    provisioning::Credentials c{};std::strcpy(c.ssid,"saved");std::strcpy(c.password,"password123");
    provisioning::CredentialStore<decltype(LittleFS)> store(LittleFS);assert(store.saveConfirmed(c));
    provisioningBegin();provisioningProcess();WiFi.associate("saved");WiFi.obtainIP(123);provisioningProcess();
    assert(!provisioning_runtime::policy.portalOpen());
    assert(command("devices/test/pwm/cmd","WiFiConfig"));assert(!provisioning_runtime::policy.portalOpen());
    assert(!command(MQTT_COMMAND_TOPIC,"ON"));assert(!command(MQTT_COMMAND_TOPIC,"ComputerOn"));
    for(const char* payload:{"ON","OFF","ComputerOn","30","wificonfig","WiFiConfig\n"}){
        assert(command(WIFI_CONFIG_MQTT_COMMAND_TOPIC,payload));assert(!provisioning_runtime::policy.portalOpen());
    }
    int disconnections=WiFi.disconnects;
    assert(command(WIFI_CONFIG_MQTT_COMMAND_TOPIC,"WiFiConfig"));provisioningProcess();
    assert(provisioning_runtime::policy.portalOpen() && WiFi.disconnects==disconnections);
    provisioningPublishHomeAssistantButton();assert(client.publications==1);
    assert(client.topic=="homeassistant/button/device001_wifi_config/config" && !client.retained);
    JsonDocument doc;assert(!deserializeJson(doc,client.body));
    assert(doc["name"]=="修改 WiFi");assert(doc["unique_id"]=="device001_wifi_config");
    assert(doc["command_topic"]=="devices/test/wifi/cmd" && doc["payload_press"]=="WiFiConfig");
    assert(doc["device"]["identifiers"][0]=="device001" && doc["device"]["name"]=="Device 001");
    assert(doc["retain"]==false && client.body.find("password123")==std::string::npos);
    client.capacity=20;provisioningPublishHomeAssistantButton();assert(client.publications==1);
    std::cout<<"wifi commands: topic isolation and real HA JSON passed\n";
}
