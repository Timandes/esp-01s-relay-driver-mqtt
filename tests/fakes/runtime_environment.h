#ifndef RUNTIME_ENVIRONMENT_H
#define RUNTIME_ENVIRONMENT_H
#include <cstdint>
#include <cstdarg>
#include <functional>
#include <string>
#include <vector>
#include <utility>
#include <cassert>
using String = std::string;
constexpr int WL_CONNECTED=3, WIFI_STA=1, HIGH=1, LOW=0;
uint32_t clockMs=0;
uint32_t millis(){return clockMs;}
long random(long){return 0;}
std::vector<std::pair<uint32_t,int>> gpio;
int level=1;
void digitalWrite(int,int value){ if(value!=level) gpio.emplace_back(clockMs,value); level=value; }
int digitalRead(int){return level;}
struct IPAddress {
 uint32_t value;
 IPAddress(uint32_t v=0):value(v){}
 operator uint32_t()const{return value;}
 bool operator==(const IPAddress& other) const{return value==other.value;}
};
struct WiFiEventStationModeDisconnected {};
struct WiFiEventHandler {};
struct Wifi {
 std::function<void(const WiFiEventStationModeDisconnected&)> disconnected;
 WiFiEventHandler onStationModeDisconnected(std::function<void(const WiFiEventStationModeDisconnected&)> f){disconnected=f;return {};}
 void emitDisconnect(){if(disconnected)disconnected({});}
 int state=WL_CONNECTED; IPAddress ip{10}; int begins=0;
 int status(){return state;} IPAddress localIP(){return ip;}
 void mode(int){} void persistent(bool){} void setAutoReconnect(bool){}
 void begin(const char*,const char*){++begins;}
} WiFi;
struct Esp {uint32_t getChipId(){return 123;}} ESP;
struct SerialFake {void printf(const char*,...) {}} Serial;
std::function<void()> timerCallback;
struct Ticker {template<class F>void attach_ms(uint32_t,F f){timerCallback=f;} };
void advance(uint32_t duration) {for(uint32_t i=0;i<duration;i+=10){ clockMs+=10; if(timerCallback) timerCallback();}}
struct WiFiClient {uint32_t timeout=0;void setTimeout(uint32_t value){timeout=value;}} wiFiClient;
struct Client {
 bool up=false, connectResult=true, subscribeResult=true;
 int attempts=0, subscriptions=0, authCalls=0, disconnects=0;
 uint16_t port=0,socketTimeout=0;
 uint32_t address=0, stall=0;
 std::string user,password;
 std::function<void()> duringConnect;
 void setServer(IPAddress ip,uint16_t p){address=ip.value;port=p;}
 void setServer(const char*,uint16_t p){address=100;port=p;}
 bool connected(){return up;}
 int state(){return connectResult ? 0 : 5;}
 bool connect(const char*){++attempts;advance(stall);if(duringConnect)duringConnect();up=connectResult;return up;}
 bool connect(const char* id,const char* u,const char* p){++authCalls;user=u;password=p;return connect(id);}
 bool subscribe(const char*){++subscriptions;return subscribeResult;}
 void disconnect(){up=false;++disconnects;}
 void setSocketTimeout(uint16_t s){socketTimeout=s;}
} client;
String composeClientId(){return "esp-01:02:03:04:05:06";}
bool subscribeMqttTopic(){return client.subscribe("command") && client.subscribe("pwm");}
#define ON_BOARD_LED 2
const uint8_t ON_BOARD_LED_NORMAL_STATE=LOW;
const char* MQTT_HOST="broker.test";
#ifndef LEGACY_CONFIG
#define MQTT_PORT 2883
#endif
const char* MQTT_MDNS_SERVICE_INSTANCE="";
const char* MQTT_USERNAME="device";
const char* MQTT_PASSWORD="";
class MDNSResponder {
public:
 using hMDNSServiceQuery=const void*;
 enum class AnswerType:uint32_t {ServiceDomain=1,HostDomainAndPort=2,Txt=4,IP4Address=8};
 struct MDNSServiceInfo {
  std::string name; uint32_t address;uint16_t port;
  const char* serviceDomain(){return name.c_str();}
  bool hostPortAvailable(){return port!=0;} uint16_t hostPort(){return port;}
  bool IP4AddressAvailable(){return address!=0;}
  std::vector<IPAddress> IP4Adresses(){return {IPAddress(address)};}
 };
 using Callback=std::function<void(const MDNSServiceInfo&,AnswerType,bool)>;
 Callback callback;
 std::vector<Callback> oldCallbacks;
 bool beginOk=true,installOk=true;
 int installs=0,removes=0,closes=0;
 bool begin(const char*){return beginOk;}
 bool close(){++closes;return true;}
 bool update(){return true;}
 hMDNSServiceQuery installServiceQuery(const char* service,const char* protocol,Callback cb){
  assert(std::string(service)=="mqtt" && std::string(protocol)=="tcp");
  ++installs; if(!installOk)return nullptr;callback=cb;return this;
 }
 bool removeServiceQuery(hMDNSServiceQuery){++removes;oldCallbacks.push_back(callback);callback={};return true;}
 void answer(std::string name,uint32_t ip,uint16_t port,bool added=true,AnswerType type=AnswerType::IP4Address){assert(callback);callback({name,ip,port},type,added);}
} MDNS;
#endif
