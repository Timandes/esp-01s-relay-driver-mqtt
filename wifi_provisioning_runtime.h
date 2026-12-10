#ifndef WIFI_PROVISIONING_RUNTIME_H
#define WIFI_PROVISIONING_RUNTIME_H
#ifdef WIFI_PROVISIONING_ENABLED
#include <WiFiManager.h>
#include <LittleFS.h>
#include <flash_hal.h>
#include "wifi_provisioning_policy.h"
#include "wifi_credential_store.h"
#include "wifi_portal_access.h"
extern "C" {
#include <user_interface.h>
}
#ifdef MQTT_MDNS_DISCOVERY_ENABLED
#include "wifi_mdns_lifecycle.h"
#endif
inline void provisioningBegin();
inline void provisioningProcess();
inline provisioning::SubmitResult provisioningSubmit(const provisioning::Credentials&);
namespace provisioning_runtime {
static provisioning::Policy policy({WIFI_CONFIG_OFFLINE_TIMEOUT_MS,WIFI_CONFIG_PORTAL_TIMEOUT_MS,WIFI_CONFIG_CONNECT_TIMEOUT_MS,WIFI_CONFIG_STABLE_TIME_MS});
static std::unique_ptr<WiFiManager> manager;
static bool configured=false,storeReady=false,portalVerified=false;
static uint32_t lastPortalAttempt=0;
static provisioning::Credentials saved{};
static const char* result="ready";
static const char* lastError="";
}
inline bool provisioningApSecure(){
    if(!provisioning::validApPassword(WIFI_CONFIG_AP_PASSWORD) || !(wifi_get_opmode() & SOFTAP_MODE) || !uint32_t(WiFi.softAPIP()))return false;
    softap_config actual{};
    if(!wifi_softap_get_config(&actual))return false;
    char expected[32];snprintf(expected,sizeof(expected),"Device-Setup-%06x",ESP.getChipId());
    const size_t ssidLength=std::strlen(expected),keyLength=std::strlen(WIFI_CONFIG_AP_PASSWORD);
    return actual.authmode==AUTH_WPA2_PSK && actual.ssid_len==ssidLength &&
           std::memcmp(actual.ssid,expected,ssidLength)==0 &&
           std::memcmp(actual.password,WIFI_CONFIG_AP_PASSWORD,keyLength+1)==0;
}
inline bool provisioningPortalClientAllowed(){
    using namespace provisioning_runtime;
    if(!manager || !manager->server || !policy.portalOpen() || !portalVerified || !provisioningApSecure())return false;
    auto client=manager->server->client();
    if(client.localIP()!=WiFi.softAPIP())return false;
    const uint32_t remote=uint32_t(client.remoteIP());bool associated=false;
    auto* station=wifi_softap_get_station_info();
    for(auto* entry=station;entry;entry=STAILQ_NEXT(entry,next))if(entry->ip.addr==remote && remote!=0)associated=true;
    wifi_softap_free_station_info();return associated;
}
namespace provisioning_runtime {
class PortalGuard : public ESP8266WebServer::RequestHandlerType {
public:
    bool canHandle(HTTPMethod method,const String& uri) override {
        return !provisioning::portalRouteAllowed(provisioningPortalClientAllowed(),true,uri.c_str(),method==HTTP_POST) ||
               (method!=HTTP_GET && method!=HTTP_POST);
    }
    bool handle(ESP8266WebServer& server,HTTPMethod,const String&) override {
        server.send(403,"text/plain","Unavailable");return true;
    }
};
inline void setupPortalRoutes(){
    portalVerified=provisioningApSecure();
    // The library cannot abort setupHTTPServer from its callback. On failure,
    // bind its temporary server to loopback and let the guard reject everything.
    const IPAddress address=portalVerified?WiFi.softAPIP():IPAddress(127,0,0,1);
    manager->server.reset(new WiFiManager::WM_WebServer(address,80));
    auto& server=*manager->server;
    server.addHandler(new PortalGuard());
    server.on("/wifisave",HTTP_ANY,[]{
        auto& server=*manager->server;
        if(server.method()!=HTTP_POST){server.send(405,"text/plain","POST required");return;}
        String ssid=server.arg("s"),password=server.arg("p");
        if(!server.hasArg("s") || !server.hasArg("p") || ssid.length()>32 || password.length()>64 ||
           std::strlen(ssid.c_str())!=ssid.length() || std::strlen(password.c_str())!=password.length()){
            server.send(400,"text/plain","Invalid network settings");return;
        }
        provisioning::Credentials candidate{};
        std::memcpy(candidate.ssid,ssid.c_str(),ssid.length());std::memcpy(candidate.password,password.c_str(),password.length());
        const auto submitted=provisioningSubmit(candidate);candidate=provisioning::Credentials{};
        if(submitted!=provisioning::SubmitResult::Accepted){
            if(submitted==provisioning::SubmitResult::Unavailable)server.send(503,"text/plain","Storage unavailable; cannot save WiFi");
            else server.send(submitted==provisioning::SubmitResult::Invalid?400:409,"text/plain","Invalid or busy; retry after the current attempt");
            return;
        }
        server.send(202,"text/html; charset=utf-8",F("<!doctype html><meta charset='utf-8'><p>已收到，正在验证。成功保存后热点关闭；若失败，请重连热点查看并重试。WiFi 成功不保证 MQTT 已连接。</p><pre id='status'></pre><a href='/wifi'>重新配置</a><script>setInterval(()=>fetch('/status').then(r=>r.json()).then(s=>{document.getElementById('status').textContent=s.busy?'正在验证或恢复旧网络，请稍候。':s.error==='storage_error'?'保存失败：设备存储异常，未保存新配置。':s.error?'新网络验证失败，请重新填写 WiFi 信息。':s.state==='saved'?'WiFi 已保存，热点即将关闭。':'等待配置。';}).catch(()=>{}),1000)</script>"));
    });
    server.on("/status",HTTP_ANY,[]{
        auto& server=*manager->server;
        String body="{\"state\":\"";body+=result;body+="\",\"busy\":";body+=policy.busy()?"true":"false";
        body+=",\"storage_ready\":";body+=storeReady?"true":"false";body+=",\"error\":\"";body+=lastError;body+="\"}";
        server.send(200,"application/json",body);
    });
    server.on("/cancel",HTTP_ANY,[]{
        const bool cancelled=policy.cancelPortal();
        manager->server->send(cancelled?200:409,"text/plain",cancelled?"Cancelled; portal will close":"Cannot cancel first setup, recovery or an active attempt");
    });
}
inline void closePortal();
inline void openPortal(){
    if(manager || !configured)return;
    lastPortalAttempt=millis();portalVerified=false;
    manager.reset(new WiFiManager());manager->setRestorePersistent(false);
    manager->setConfigPortalBlocking(false);manager->setConfigPortalTimeout(0);
    manager->setShowPassword(false);manager->setShowStaticFields(false);manager->setShowDnsFields(false);
    const char* menu[]={"wifi"};manager->setMenu(menu,1);
    manager->setCustomHeadElement("<script>addEventListener('DOMContentLoaded',()=>{let p=document.createElement('p');p.textContent='成功保存后热点关闭；WiFi 成功不代表 MQTT 已连接。';document.body.appendChild(p);let f=document.createElement('form');f.method='POST';f.action='/cancel';f.innerHTML='<button>取消修改</button>';document.body.appendChild(f);})</script>");
    manager->setWebServerCallback(setupPortalRoutes);
    char name[32];snprintf(name,sizeof(name),"Device-Setup-%06x",ESP.getChipId());
    manager->startConfigPortal(name,WIFI_CONFIG_AP_PASSWORD);
    if(!manager->getConfigPortalActive() || !portalVerified || !provisioningApSecure()){
        closePortal();result="portal_error";lastError="ap_security_error";
        Serial.println("WiFi provisioning AP security verification failed");
    }else if(std::strcmp(lastError,"ap_security_error")==0){
        lastError=storeReady?"":"storage_error";result=storeReady?"ready":"storage_error";
    }
}
inline void closePortal(){
    portalVerified=false;
    if(!manager)return;
    // The library shutdown path delays 1s and may reconnect its own station.
    // Stop public server handles and destroy the manager instead; application owns STA.
    if(manager->server)manager->server->stop();
    if(manager->dnsServer)manager->dnsServer->stop();
    manager.reset();WiFi.scanDelete();
#ifdef MQTT_MDNS_DISCOVERY_ENABLED
    provisioning::leaveAccessPointMdnsGroup();
#endif
    WiFi.softAPdisconnect(false);WiFi.mode(WIFI_STA);WiFi.persistent(false);
}
}
inline void provisioningRequestPortal(){
    if(provisioning_runtime::configured)provisioning_runtime::policy.requestPortal(millis());
}

namespace provisioning_runtime {
static provisioning::CredentialStore<decltype(LittleFS)> store(LittleFS);
static provisioning::Credentials attempt{};
static bool attemptActive=false,associated=false,ipReceived=false;
static bool connectionPending=false,waitingForDisconnect=false;
static uint32_t pendingConnectionAt=0;
static uint32_t linkGeneration=0;
static WiFiEventHandler connectedHandler,ipHandler,disconnectedHandler;
inline bool mountStorage(){
    LittleFS.setConfig(LittleFSConfig(false));
    if(LittleFS.begin())return true;
    if(FS_PHYS_SIZE==0)return false;
    uint32_t words[64];
    for(uint32_t offset=0;offset<FS_PHYS_SIZE;offset+=sizeof(words)){
        const size_t count=FS_PHYS_SIZE-offset<sizeof(words)?FS_PHYS_SIZE-offset:sizeof(words);
        if(!ESP.flashRead(FS_PHYS_ADDR+offset,words,count))return false;
        for(size_t i=0;i<count/sizeof(uint32_t);++i)if(words[i]!=0xffffffffu)return false;
        yield();
    }
    return LittleFS.format() && LittleFS.begin();
}
inline bool validConfiguration(){
    if(!provisioning::validApPassword(WIFI_CONFIG_AP_PASSWORD) || !WIFI_CONFIG_MQTT_COMMAND_TOPIC || !*WIFI_CONFIG_MQTT_COMMAND_TOPIC ||
       std::strchr(WIFI_CONFIG_MQTT_COMMAND_TOPIC,'#') || std::strchr(WIFI_CONFIG_MQTT_COMMAND_TOPIC,'+') ||
       std::strcmp(WIFI_CONFIG_MQTT_COMMAND_TOPIC,MQTT_COMMAND_TOPIC)==0)return false;
#ifdef PWM_ENABLED
    if(std::strcmp(WIFI_CONFIG_MQTT_COMMAND_TOPIC,PWM_MQTT_COMMAND_TOPIC)==0)return false;
#endif
#ifdef TACHO_ENABLED
    if(std::strcmp(WIFI_CONFIG_MQTT_COMMAND_TOPIC,TACHO_MQTT_COMMAND_TOPIC)==0)return false;
#endif
    for(uint32_t duration:{WIFI_CONFIG_OFFLINE_TIMEOUT_MS,WIFI_CONFIG_PORTAL_TIMEOUT_MS,WIFI_CONFIG_CONNECT_TIMEOUT_MS,WIFI_CONFIG_STABLE_TIME_MS})
        if(!duration || duration>=0x80000000u)return false;
    return true;
}
inline void beginConnection(const provisioning::Credentials& credentials){
    attempt=credentials;attemptActive=false;associated=false;ipReceived=false;
    // An associated station waiting for DHCP is not WL_CONNECTED yet, but
    // its queued disconnect must also finish before a new attempt starts.
    connectionPending=true;
    mqttRuntimeNetworkChanged();WiFi.persistent(false);WiFi.setAutoReconnect(false);
    // Core ignores disconnect() with STA disabled (first-setup portal).
    // Enable it first so SDK reconnects are drained before our begin.
    WiFi.mode(manager?WIFI_AP_STA:WIFI_STA);
    // mode() can yield and deliver an older event; arm for this disconnect
    // only after it returns, before issuing the SDK operation.
    waitingForDisconnect=true;pendingConnectionAt=millis();
    WiFi.disconnect(false,false);
}
inline void startPendingConnection(){
    if(!connectionPending)return;
    if(waitingForDisconnect){
        // Keep servicing the main loop while the old SDK disconnect completes.
        // A lost callback must not hold a disconnected station indefinitely.
        if(WiFi.status()==WL_CONNECTED || uint32_t(millis()-pendingConnectionAt)<1000)return;
        waitingForDisconnect=false;
    }
    connectionPending=false;attemptActive=true;
    WiFi.begin(attempt.ssid,attempt.password);
}
inline provisioning::NetworkState snapshot(){
    const bool connected=WiFi.status()==WL_CONNECTED;
    const bool matches=attemptActive && associated && ipReceived && connected && WiFi.SSID()==attempt.ssid;
    return provisioning::NetworkState{connected,matches,uint32_t(WiFi.localIP()),linkGeneration};
}
}
inline provisioning::SubmitResult provisioningSubmit(const provisioning::Credentials& candidate){
    using namespace provisioning_runtime;
    if(!configured || !storeReady || !manager || !portalVerified || !provisioningApSecure())return provisioning::SubmitResult::Unavailable;
    const auto submitted=policy.submit(candidate,millis());
    if(submitted==provisioning::SubmitResult::Accepted){
        // The policy has a new candidate before its connect effect runs. The
        // preceding saved-network attempt must not validate that candidate.
        attemptActive=false;associated=false;ipReceived=false;lastError="";result="verifying";
    }
    return submitted;
}
inline void provisioningBegin(){
    using namespace provisioning_runtime;
    WiFi.persistent(false);WiFi.setAutoReconnect(false);WiFi.mode(WIFI_STA);
    // Discard any already-connected SDK network before choosing application records.
    WiFi.disconnect(false,false);
    configured=validConfiguration();
    if(!configured){result="configuration_error";Serial.println("Invalid WiFi provisioning configuration");return;}
    connectedHandler=WiFi.onStationModeConnected([](const WiFiEventStationModeConnected& event){
        ++linkGeneration;associated=attemptActive && event.ssid==attempt.ssid;ipReceived=false;
    });
    ipHandler=WiFi.onStationModeGotIP([](const WiFiEventStationModeGotIP& event){
        ipReceived=attemptActive && associated && WiFi.status()==WL_CONNECTED && uint32_t(event.ip)!=0 && WiFi.SSID()==attempt.ssid;
        mqttRuntimeNetworkChanged();
    });
    disconnectedHandler=WiFi.onStationModeDisconnected([](const WiFiEventStationModeDisconnected&){
        ++linkGeneration;associated=false;ipReceived=false;waitingForDisconnect=false;mqttRuntimeNetworkChanged();
    });
    storeReady=mountStorage();
    const auto loaded=storeReady?store.load(saved):provisioning::LoadResult::IoError;
    if(loaded!=provisioning::LoadResult::Found)saved=provisioning::Credentials{};
    result=storeReady?"ready":"storage_error";lastError=storeReady?"":"storage_error";
    policy.begin(loaded==provisioning::LoadResult::Found,millis());
}
inline void provisioningProcess(){
    using namespace provisioning_runtime;
    if(!configured)return;
    if(manager && !provisioningApSecure()){
        closePortal();lastPortalAttempt=millis();lastError="ap_security_error";result="portal_error";
    }
    if(manager)manager->process();
    if(policy.portalOpen() && !manager && !policy.busy() && uint32_t(millis()-lastPortalAttempt)>=30000)openPortal();
    const bool wasBusy=policy.busy();
    const auto net=snapshot();
    const auto effects=policy.tick(millis(),net);
    if(effects.openPortal)openPortal();
    if(effects.connect==provisioning::ConnectTarget::Candidate){result="verifying";beginConnection(policy.candidate());}
    else if(effects.connect==provisioning::ConnectTarget::Saved){
        if(wasBusy){result="restoring_previous";if(!*lastError)lastError="connection_failed";}
        beginConnection(saved);
    }else if(effects.connect==provisioning::ConnectTarget::Disconnect){
        connectionPending=false;waitingForDisconnect=false;
        attemptActive=false;associated=false;ipReceived=false;attempt=provisioning::Credentials{};
        WiFi.persistent(false);WiFi.setAutoReconnect(false);WiFi.disconnect(false,false);result="connection_failed";if(!*lastError)lastError="connection_failed";
    }
    if(effects.saveCandidate){
        const auto candidate=policy.candidate();
        const bool stored=storeReady && store.saveConfirmed(candidate);
        if(stored){saved=candidate;result="saved";lastError="";}else{result="storage_error";lastError="storage_error";}
        if(!stored){
            // Rollback is queued for the next tick: candidate association/IP
            // must become invalid before the policy can observe that tick.
            attemptActive=false;associated=false;ipReceived=false;
        }
        policy.completeSave(stored,millis());
    }else if(wasBusy && !policy.busy()){
        result=net.ready()?"previous_network_restored":*saved.ssid?"previous_network_unavailable":"connection_failed";
    }
    if(effects.closePortal)closePortal();
    startPendingConnection();
    if(net.ready() && !policy.busy())WiFi.setAutoReconnect(true);
}

inline bool provisioningHandleMqttCommand(const char* topic,const byte* payload,unsigned int length){
    const bool open=payload && length==sizeof("WiFiConfig")-1 && std::memcmp(payload,"WiFiConfig",length)==0;
    if(topic && WIFI_CONFIG_MQTT_COMMAND_TOPIC && std::strcmp(topic,WIFI_CONFIG_MQTT_COMMAND_TOPIC)==0){
        if(open)provisioningRequestPortal();
        return true;
    }
    return open; // reserved payload on any other topic must not become PWM zero
}
#ifdef HOME_ASSISTANT_MQTT_DISCOVER_ENABLED
inline void provisioningPublishHomeAssistantButton(){
    String identifier=HOME_ASSISTANT_DEVICE_IDENTIFIER;identifier+="_wifi_config";
    String topic=HOME_ASSISTANT_TOPIC_PREFIX;topic+="/button/";topic+=identifier;topic+="/config";
    JsonDocument doc;
    doc["name"]="修改 WiFi";doc["unique_id"]=identifier;doc["command_topic"]=WIFI_CONFIG_MQTT_COMMAND_TOPIC;
    doc["payload_press"]="WiFiConfig";doc["retain"]=false;
    doc["device"]["identifiers"][0]=HOME_ASSISTANT_DEVICE_IDENTIFIER;
    doc["device"]["name"]=HOME_ASSISTANT_DEVICE_NAME;
    String payload;serializeJson(doc,payload);
    if(topic.length()+payload.length()+7>client.getBufferSize()){
        Serial.println("WiFi configuration button exceeds MQTT buffer");return;
    }
    client.publish(topic.c_str(),payload.c_str(),false);
}
#endif
#endif
#endif
