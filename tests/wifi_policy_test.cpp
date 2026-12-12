#include "../wifi_provisioning_policy.h"
#include <cassert>
#include <cstring>
#include <iostream>
using namespace provisioning;
static const Settings settings{180000,600000,30000,10000};
static const NetworkState down{false,false,0}, oldUp{true,false,123}, candidateUp{true,true,234};
static Credentials credentials(const char* ssid="new-network",const char* password="password123") {
    Credentials c{}; std::strcpy(c.ssid,ssid); std::strcpy(c.password,password); return c;
}
static void initial_and_recovery() {
    Policy first(settings); first.begin(false,0);
    assert(first.tick(0,down).openPortal && first.portalOpen());
    assert(!first.tick(1000000,down).closePortal);
    Policy saved(settings); saved.begin(true,0);
    assert(saved.tick(0,down).connect==ConnectTarget::Saved);
    assert(!saved.tick(179999,down).openPortal);
    assert(saved.tick(180000,down).openPortal);
    assert(saved.tick(180001,oldUp).closePortal);
    assert(!saved.portalOpen());
}
static void candidate_validation() {
    Policy p(settings); p.begin(true,0); p.tick(0,oldUp);
    assert(p.requestPortal(1)); p.tick(1,oldUp);
    assert(p.submit(credentials(),2)==SubmitResult::Accepted);
    assert(p.tick(2,oldUp).connect==ConnectTarget::Candidate);
    assert(!p.tick(3,oldUp).saveCandidate); // stale old IP must not validate the attempt
    assert(!p.tick(10,candidateUp).saveCandidate);
    assert(!p.tick(10009,candidateUp).saveCandidate);
    assert(p.tick(10010,candidateUp).saveCandidate);
    assert(!p.tick(10011,candidateUp).saveCandidate);
    p.completeSave(true,10012);
    assert(p.tick(10012,candidateUp).closePortal);
    assert(!p.portalOpen());
}
static void failure_and_busy() {
    Policy p(settings); p.begin(true,0); p.tick(0,oldUp); p.requestPortal(0); p.tick(0,oldUp);
    assert(p.submit(credentials(),10)==SubmitResult::Accepted);
    assert(p.submit(credentials("other"),11)==SubmitResult::Busy);
    assert(std::strcmp(p.candidate().ssid,"new-network")==0);
    p.tick(10,down);
    assert(p.tick(30010,down).connect==ConnectTarget::Saved);
    assert(p.portalOpen());
    p.tick(30011,NetworkState{true,true,123});
    assert(!p.tick(630010,oldUp).closePortal);
    assert(p.tick(630011,oldUp).closePortal);
    Policy first(settings); first.begin(false,0); first.tick(0,down); first.submit(credentials(),1); first.tick(1,down);
    assert(first.tick(30001,down).connect==ConnectTarget::Disconnect);
    assert(first.portalOpen());
}
static void stability_loss_and_store_failure() {
    for (bool storeFailure : {false,true}) {
        Policy p(settings); p.begin(true,0); p.tick(0,oldUp); p.requestPortal(1); p.tick(1,oldUp);
        p.submit(credentials(),2); p.tick(2,down); p.tick(3,candidateUp);
        if(storeFailure) { assert(p.tick(10003,candidateUp).saveCandidate); p.completeSave(false,10004); }
        assert(p.tick(10004,down).connect==ConnectTarget::Saved);
        assert(p.portalOpen());
        p.tick(40004,down); // old network also absent: recovery portal must not expire
        assert(!p.tick(1000000,down).closePortal);
    }
}
static void manual_deadline_and_wrap() {
    for(uint32_t start : {0u,0xffff0000u}) {
        Policy p(settings); p.begin(true,start); p.tick(start,oldUp); p.requestPortal(start); p.tick(start,oldUp);
        assert(!p.requestPortal(start+500000u));
        assert(!p.tick(start+599999u,oldUp).closePortal);
        assert(p.tick(start+600000u,oldUp).closePortal);
    }
}
static void input_validation() {
    assert(validCredentials(credentials())); assert(validCredentials(credentials("hidden","")));
    assert(!validCredentials(credentials("","password123")));
    assert(!validCredentials(credentials("ssid","short")));
    Credentials c=credentials(); std::memset(c.ssid,'x',sizeof(c.ssid)); assert(!validCredentials(c));
    c=credentials(); std::memset(c.password,'a',64); c.password[64]=0; assert(validCredentials(c));
    c.password[12]='z'; assert(!validCredentials(c));
}
int main(){initial_and_recovery();candidate_validation();failure_and_busy();stability_loss_and_store_failure();manual_deadline_and_wrap();input_validation();std::cout<<"wifi policy: behavior checks passed\n";}
