#ifndef WIFI_PROVISIONING_RUNTIME_H
#define WIFI_PROVISIONING_RUNTIME_H
#ifdef WIFI_PROVISIONING_ENABLED
#include <WiFiManager.h>
#include <LittleFS.h>
#include "wifi_provisioning_policy.h"
#include "wifi_credential_store.h"
#include "wifi_portal_access.h"
extern "C" {
#include <user_interface.h>
}
inline void provisioningBegin();
inline void provisioningProcess();
inline provisioning::SubmitResult provisioningSubmit(const provisioning::Credentials&);
namespace provisioning_runtime {
static provisioning::Policy policy({WIFI_CONFIG_OFFLINE_TIMEOUT_MS,WIFI_CONFIG_PORTAL_TIMEOUT_MS,WIFI_CONFIG_CONNECT_TIMEOUT_MS,WIFI_CONFIG_STABLE_TIME_MS});
static std::unique_ptr<WiFiManager> manager;
static bool configured=false,storeReady=false;
static provisioning::Credentials saved{};
static const char* result="ready";
}
inline bool provisioningPortalClientAllowed(){
    using namespace provisioning_runtime;
    if(!manager || !manager->server || !policy.portalOpen())return false;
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
    manager->server.reset(new WiFiManager::WM_WebServer(WiFi.softAPIP(),80));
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
            server.send(submitted==provisioning::SubmitResult::Invalid?400:409,"text/plain","Invalid or busy; retry after the current attempt");return;
        }
        server.send(202,"text/html; charset=utf-8",F("<!doctype html><meta charset='utf-8'><p>已收到，正在验证。成功保存后热点关闭；若失败，请重连热点查看并重试。WiFi 成功不保证 MQTT 已连接。</p><pre id='status'></pre><a href='/wifi'>重新配置</a><script>setInterval(()=>fetch('/status').then(r=>r.text()).then(t=>document.getElementById('status').textContent=t).catch(()=>{}),1000)</script>"));
    });
    server.on("/status",HTTP_ANY,[]{
        auto& server=*manager->server;
        String body="{\"state\":\"";body+=result;body+="\",\"busy\":";body+=policy.busy()?"true":"false";
        body+=",\"storage_ready\":";body+=storeReady?"true":"false";body+="}";
        server.send(200,"application/json",body);
    });
    server.on("/cancel",HTTP_ANY,[]{
        const bool cancelled=policy.cancelPortal();
        manager->server->send(cancelled?200:409,"text/plain",cancelled?"Cancelled; portal will close":"Cannot cancel first setup, recovery or an active attempt");
    });
}
inline void openPortal(){
    if(manager || !configured)return;
    manager.reset(new WiFiManager());manager->setRestorePersistent(false);
    manager->setConfigPortalBlocking(false);manager->setConfigPortalTimeout(0);
    manager->setShowPassword(false);manager->setShowStaticFields(false);manager->setShowDnsFields(false);
    const char* menu[]={"wifi"};manager->setMenu(menu,1);
    manager->setCustomHeadElement("<script>addEventListener('DOMContentLoaded',()=>{let p=document.createElement('p');p.textContent='成功保存后热点关闭；WiFi 成功不代表 MQTT 已连接。';document.body.appendChild(p);let f=document.createElement('form');f.method='POST';f.action='/cancel';f.innerHTML='<button>取消修改</button>';document.body.appendChild(f);})</script>");
    manager->setWebServerCallback(setupPortalRoutes);
    char name[32];snprintf(name,sizeof(name),"Device-Setup-%06x",ESP.getChipId());
    manager->startConfigPortal(name,WIFI_CONFIG_AP_PASSWORD);
    if(!manager->getConfigPortalActive()){manager.reset();result="portal_error";}
}
inline void closePortal(){
    if(!manager)return;
    // The library shutdown path delays 1s and may reconnect its own station.
    // Stop public server handles and destroy the manager instead; application owns STA.
    if(manager->server)manager->server->stop();
    if(manager->dnsServer)manager->dnsServer->stop();
    manager.reset();WiFi.scanDelete();WiFi.softAPdisconnect(false);WiFi.mode(WIFI_STA);WiFi.persistent(false);
}
}
inline void provisioningRequestPortal(){
    if(provisioning_runtime::configured)provisioning_runtime::policy.requestPortal(millis());
}
#endif
#endif
