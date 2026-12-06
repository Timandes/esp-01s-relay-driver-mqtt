#include "fakes/provisioning/environment.h"
#include "../wifi_provisioning_runtime.h"
#include <iostream>
using namespace provisioning;
static Credentials creds(const char* name="saved",const char* password="password123"){Credentials c{};std::strcpy(c.ssid,name);std::strcpy(c.password,password);return c;}
static void tick(uint32_t now){clockMs=now;provisioningProcess();}
static void online(const char* name="saved",uint32_t ip=123){WiFi.associate(name);WiFi.obtainIP(ip);provisioningProcess();}
int main(int argc,char** argv){
    assert(argc==2);String scenario=argv[1];
    CredentialStore<decltype(LittleFS)> store(LittleFS);Credentials out{};
    if(scenario=="ap-security"){
        WiFi.failAPConfig=true;provisioningBegin();tick(0);
        assert(!WiFi.ap && !provisioning_runtime::manager);
        assert(provisioningSubmit(creds())==SubmitResult::Unavailable);
        tick(29999);assert(!WiFi.ap);
        WiFi.failAPConfig=false;tick(30000);assert(WiFi.ap && provisioning_runtime::manager);
        WiFi.apAuth=0;
        provisioning_runtime::manager->server->dispatch("/wifisave",HTTP_POST,{{"s","target"},{"p","password123"}});
        assert(provisioning_runtime::manager->server->code==403);
        tick(30001);assert(!WiFi.ap && !provisioning_runtime::manager && WiFi.starts==0);
    }else if(scenario=="stale-sdk"){
        WiFi.state=WL_CONNECTED;WiFi.ip=IPAddress(123);WiFi.ssid="legacy-sdk-network";
        provisioningBegin();tick(0);
        assert(WiFi.ap && WiFi.status()!=WL_CONNECTED && WiFi.starts==0);
        assert(store.load(out)==LoadResult::Missing);
    }else if(scenario=="bad-fs" || scenario=="blank-fs"){
        LittleFS.mountOk=false;if(scenario=="bad-fs")ESP.flash[0]=0;
        provisioningBegin();tick(0);assert(WiFi.ap && !LittleFS.autoFormat);
        assert(LittleFS.formats==(scenario=="blank-fs"?1:0));
        if(scenario=="bad-fs")assert(provisioningSubmit(creds())==SubmitResult::Unavailable);
    }else if(scenario=="bad-ap"){
        WIFI_CONFIG_AP_PASSWORD="short";provisioningBegin();tick(0);assert(!WiFi.ap && WiFi.starts==0);
    }else if(scenario=="portal"){
        provisioningBegin();tick(0);assert(WiFi.ap);
        auto& http=*provisioning_runtime::manager->server;
        http.dispatch("/wifisave",HTTP_GET);assert(http.code==403 && WiFi.starts==0);
        http.connection.local=IPAddress(999);http.dispatch("/wifisave",HTTP_POST,{{"s","target"},{"p","password123"}});assert(http.code==403);
        http.connection.local=IPAddress(55);http.connection.remote=IPAddress(999);http.dispatch("/status",HTTP_GET);assert(http.code==403);
        http.connection.remote=IPAddress(77);
        for(const char* uri:{"/erase","/restart","/updatedone","/close"}){http.dispatch(uri,HTTP_POST);assert(http.code==403);}
        http.dispatch("/wifisave",HTTP_POST,{{"s","target"},{"p","password123"}});assert(http.code==202 && WiFi.starts==0);
        assert(store.load(out)==LoadResult::Missing);
        http.dispatch("/wifisave",HTTP_POST,{{"s","different"},{"p","password123"}});assert(http.code==409);
        tick(0);assert(WiFi.attempts.back().first=="target");
        tick(30000);assert(WiFi.ap && WiFi.state==0 && store.load(out)==LoadResult::Missing);
    }else{
        assert(store.saveConfirmed(creds()));provisioningBegin();tick(0);online();
        assert(!WiFi.ap && WiFi.starts==1 && WiFi.autoreconnect);
        if(scenario=="mqtt-only"){
            for(uint32_t now=1000;now<=900000;now+=1000)tick(now);
            assert(!WiFi.ap && WiFi.starts==1);
        }else{
            int disconnections=WiFi.disconnects;provisioningRequestPortal();tick(1);
            assert(WiFi.ap && WiFi.disconnects==disconnections && WiFi.localIP()==123);
            assert(provisioningSubmit(creds("saved","different123"))==SubmitResult::Accepted);
            assert(!provisioning_runtime::snapshot().matchesAttempt);tick(2);
            assert(WiFi.attempts.back().second=="different123");
            WiFi.ipEvent({IPAddress(123)});tick(10002); // stale old IP without a new association
            assert(store.load(out)==LoadResult::Found && std::strcmp(out.password,"password123")==0);
            if(scenario=="timeout"){
                tick(30002);assert(WiFi.attempts.back().second=="password123");tick(60002);tick(1000000);assert(WiFi.ap);
            }else{
                online();tick(10003);
                if(scenario=="inter-tick-reconnect"){
                    WiFi.disconnect();WiFi.associate("saved");WiFi.obtainIP(123);tick(20003);
                    assert(store.load(out)==LoadResult::Found && std::strcmp(out.password,"password123")==0);
                    assert(WiFi.attempts.back().second=="password123" && provisioning_runtime::policy.busy());
                    std::cout<<"wifi runtime: inter-tick-reconnect passed\n";return 0;
                }
                if(scenario=="store-failure")LittleFS.writeLimit=0;
                tick(20001);assert(std::strcmp(provisioning_runtime::saved.password,"password123")==0);
                tick(20002);tick(20003);
                if(scenario=="store-failure"){
                    assert(WiFi.ap && WiFi.attempts.back().second=="password123");
                    assert(provisioning_runtime::policy.busy() && !WiFi.autoreconnect);
                    assert(provisioningSubmit(creds("other"))==SubmitResult::Busy);
                    provisioning_runtime::manager->server->dispatch("/status",HTTP_GET);
                    assert(provisioning_runtime::manager->server->body.find("\"error\":\"storage_error\"")!=String::npos);
                    assert(store.load(out)==LoadResult::Found && std::strcmp(out.password,"password123")==0);
                }else{
                    if(WiFi.ap || !WiFi.autoreconnect)std::cerr<<"state="<<provisioning_runtime::result<<" busy="<<provisioning_runtime::policy.busy()<<" ip="<<uint32_t(WiFi.localIP())<<" matches="<<provisioning_runtime::snapshot().matchesAttempt<<" starts="<<WiFi.starts<<" now="<<clockMs<<"\n";
                    assert(!WiFi.ap && WiFi.autoreconnect);
                    assert(store.load(out)==LoadResult::Found && std::strcmp(out.password,"different123")==0);
                }
            }
            assert(mqttInvalidations>=2);
        }
    }
    assert(WiFi.persistentWrites==0);assert(Serial.log.find("password123")==String::npos);
    std::cout<<"wifi runtime: "<<scenario<<" passed\n";
}
