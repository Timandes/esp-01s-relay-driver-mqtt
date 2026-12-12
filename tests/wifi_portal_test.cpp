#include "../wifi_portal_access.h"
#include "../wifi_provisioning_policy.h"
#include <cassert>
#include <iostream>
using namespace provisioning;
int main(){
    assert(!validApPassword(nullptr));assert(!validApPassword(""));assert(!validApPassword("short"));
    assert(validApPassword("ExampleOnly123"));
    assert(!validApPassword("1234567\x01"));
    assert(!validApPassword("1234567890123456789012345678901234567890123456789012345678901234"));
    assert(portalRouteAllowed(true,true,"/wifi",false));
    assert(portalRouteAllowed(true,true,"/wifisave",true));
    assert(!portalRouteAllowed(false,true,"/wifi",false));
    assert(!portalRouteAllowed(true,false,"/wifisave",true));
    assert(!portalRouteAllowed(true,true,"/wifisave",false));
    for(const char* uri : {"/erase","/restart","/update","/updatedone","/exit","/close","/paramsave","/unknown"}){
        assert(!portalRouteAllowed(true,true,uri,false));assert(!portalRouteAllowed(true,true,uri,true));
    }
    Policy p(Settings{180000,600000,30000,10000});p.begin(true,0);p.tick(0,NetworkState{true,false,1});
    p.requestPortal(0);p.tick(0,NetworkState{true,false,1});assert(p.cancelPortal());
    assert(p.tick(1,NetworkState{true,false,1}).closePortal);
    Policy first(Settings{180000,600000,30000,10000});first.begin(false,0);assert(!first.cancelPortal());
    std::cout<<"wifi portal: AP access, route isolation and cancellation passed\n";
}
