#ifndef PROVISIONING_ENVIRONMENT_H
#define PROVISIONING_ENVIRONMENT_H
#include <cstdint>
#include <cstring>
#include <cstdio>
#include <string>
#include <functional>
#include <memory>
#include <map>
#include <vector>
#include <cassert>
#include "../credential_filesystem.h"
using String=std::string;using byte=uint8_t;
#define F(x) x
constexpr int WIFI_STA=1,WIFI_AP_STA=3,WL_CONNECTED=3,WL_DISCONNECTED=7;
uint32_t clockMs=0;uint32_t millis(){return clockMs;}void yield(){}
struct IPAddress {uint32_t value;IPAddress(uint32_t v=0):value(v){}IPAddress(int a,int b,int c,int d):value(uint32_t(a)|(uint32_t(b)<<8)|(uint32_t(c)<<16)|(uint32_t(d)<<24)){}operator uint32_t()const{return value;}bool operator!=(IPAddress b)const{return value!=b.value;}};
struct WiFiEventHandler{};
struct WiFiEventStationModeConnected{String ssid;};struct WiFiEventStationModeDisconnected{};struct WiFiEventStationModeGotIP{IPAddress ip;};
struct FakeWifi {
    int state=0,modeValue=WIFI_STA,disconnects=0,starts=0,persistentWrites=0;bool autoreconnect=false,ap=false;
    IPAddress ip{};String ssid,apName,apPassword;int apAuth=3;bool failAPConfig=false;std::vector<std::pair<String,String>> attempts;
    bool deferDisconnectEvents=false,pendingDisconnectEvent=false,connectionStarted=false,connectSdkOnEnable=false,disconnectEventOnEnable=false;
    std::function<void(const WiFiEventStationModeConnected&)> connectedEvent;
    std::function<void(const WiFiEventStationModeGotIP&)> ipEvent;
    std::function<void(const WiFiEventStationModeDisconnected&)> disconnectedEvent;
    int status(){return state;}IPAddress localIP(){return ip;}IPAddress softAPIP(){return IPAddress(55);}String SSID(){return ssid;}
    void persistent(bool on){if(on)++persistentWrites;}void mode(int m){const bool enabling=!(modeValue&WIFI_STA) && (m&WIFI_STA);modeValue=m;if(enabling && disconnectEventOnEnable && disconnectedEvent)disconnectedEvent({});if(enabling && connectSdkOnEnable){state=WL_CONNECTED;ip=IPAddress(123);ssid="legacy-sdk-network";}}void setAutoReconnect(bool on){autoreconnect=on;}
    bool disconnect(bool=false,bool=false){++disconnects;if(!(modeValue&WIFI_STA))return true;state=0;ip=IPAddress();connectionStarted=false;if(deferDisconnectEvents)pendingDisconnectEvent=true;else if(disconnectedEvent)disconnectedEvent({});return true;}
    void deliverDisconnectEvent(){assert(pendingDisconnectEvent);pendingDisconnectEvent=false;connectionStarted=false;state=0;ip=IPAddress();if(disconnectedEvent)disconnectedEvent({});}
    void begin(const char* s,const char* p){++starts;connectionStarted=true;ssid=s;attempts.emplace_back(s,p);state=0;ip=IPAddress();}
    void scanDelete(){}void softAPdisconnect(bool){ap=false;}
    template<class F>WiFiEventHandler onStationModeConnected(F f){connectedEvent=f;return {};}
    template<class F>WiFiEventHandler onStationModeGotIP(F f){ipEvent=f;return {};}
    template<class F>WiFiEventHandler onStationModeDisconnected(F f){disconnectedEvent=f;return {};}
    void associate(const char* s){if(deferDisconnectEvents && !connectionStarted)return;ssid=s;state=WL_DISCONNECTED;ip=IPAddress();if(connectedEvent)connectedEvent({ssid});}
    void obtainIP(uint32_t addr){if(deferDisconnectEvents && !connectionStarted)return;state=WL_CONNECTED;ip=IPAddress(addr);if(ipEvent)ipEvent({ip});}
} WiFi;
struct FakeEsp {
    std::vector<uint8_t> flash=std::vector<uint8_t>(512,255);
    uint32_t getChipId(){return 123;}
    bool flashRead(uint32_t addr,uint32_t* buf,size_t n){if(addr+n>flash.size())return false;std::memcpy(buf,flash.data()+addr,n);return true;}
} ESP;
struct FakeSerial {std::string log;void println(const char* s){log+=s;log+='\n';}} Serial;
int mqttInvalidations=0;void mqttRuntimeNetworkChanged(){++mqttInvalidations;}
struct LittleFSConfig {bool automatic;explicit LittleFSConfig(bool a=true):automatic(a){}};
struct FakeLittleFS:CredentialFilesystem {
    bool mountOk=true;bool autoFormat=true;int formats=0;
    void setConfig(LittleFSConfig c){autoFormat=c.automatic;}
    bool begin(){return mountOk;}bool format(){++formats;mountOk=true;files.clear();return true;}
} LittleFS;
#define WIFI_PROVISIONING_ENABLED
const char* WIFI_CONFIG_AP_PASSWORD="ExampleOnly123";
const char* WIFI_CONFIG_MQTT_COMMAND_TOPIC="devices/test/wifi/cmd";
const uint32_t WIFI_CONFIG_OFFLINE_TIMEOUT_MS=180000,WIFI_CONFIG_PORTAL_TIMEOUT_MS=600000,WIFI_CONFIG_CONNECT_TIMEOUT_MS=30000,WIFI_CONFIG_STABLE_TIME_MS=10000;
const char* MQTT_COMMAND_TOPIC="devices/test/switch/cmd";
enum HTTPMethod {HTTP_ANY,HTTP_GET,HTTP_HEAD,HTTP_POST,HTTP_PUT};
struct FakeHttpClient {IPAddress local{55},remote{77};IPAddress localIP(){return local;}IPAddress remoteIP(){return remote;}};
struct ESP8266WebServer {
    struct RequestHandlerType {virtual ~RequestHandlerType(){};virtual bool canHandle(HTTPMethod,const String&){return false;}virtual bool handle(ESP8266WebServer&,HTTPMethod,const String&){return false;}};
    FakeHttpClient connection;std::vector<std::unique_ptr<RequestHandlerType>> guards;
    std::map<std::string,std::function<void()>> handlers;std::map<std::string,std::string> arguments;HTTPMethod verb=HTTP_GET;
    int code=0;std::string body;bool stopped=false;
    explicit ESP8266WebServer(IPAddress,int=80){}
    FakeHttpClient client(){return connection;}HTTPMethod method(){return verb;}
    void addHandler(RequestHandlerType* p){guards.emplace_back(p);}
    template<class F>void on(const char* uri,HTTPMethod,F f){handlers[uri]=f;}
    String arg(const char* name){return arguments[name];}bool hasArg(const char* name){return arguments.count(name)!=0;}
    void send(int status,const char*,const String& content){code=status;body=content;}
    void stop(){stopped=true;}
    void dispatch(const char* uri,HTTPMethod method,std::map<std::string,std::string> args={}){
        verb=method;arguments=std::move(args);code=0;body.clear();
        for(auto& g:guards)if(g->canHandle(method,uri)){g->handle(*this,method,uri);return;}
        auto it=handlers.find(uri);if(it!=handlers.end())it->second();else code=404;
    }
};
struct FakeDns {void stop(){}};
struct WiFiManager {
    using WM_WebServer=ESP8266WebServer;
    std::unique_ptr<ESP8266WebServer> server;std::unique_ptr<FakeDns> dnsServer;
    std::function<void()> callback;bool active=false;
    void setRestorePersistent(bool){}void setConfigPortalBlocking(bool){}void setConfigPortalTimeout(int){}
    void setShowPassword(bool){}void setShowStaticFields(bool){}void setShowDnsFields(bool){}void setMenu(const char**,int){}
    void setCustomHeadElement(const char*){}void setWebServerCallback(std::function<void()> f){callback=f;}
    void startConfigPortal(const char* name,const char* password){assert(std::strlen(password)>=8);WiFi.ap=true;active=true;WiFi.apName=name;WiFi.apPassword=WiFi.failAPConfig?"":password;WiFi.apAuth=WiFi.failAPConfig?0:3;dnsServer.reset(new FakeDns());callback();}
    bool getConfigPortalActive(){return active;}void process(){}
};
#endif
