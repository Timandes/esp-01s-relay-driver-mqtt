#ifndef WIFI_PROVISIONING_POLICY_H
#define WIFI_PROVISIONING_POLICY_H
#include "wifi_credentials.h"
namespace provisioning {
struct Settings { uint32_t offlineMs,portalMs,connectMs,stableMs; };
struct NetworkState {
    bool connected,matchesAttempt; uint32_t ipv4,generation;
    NetworkState(bool c=false,bool m=false,uint32_t ip=0,uint32_t g=0):connected(c),matchesAttempt(m),ipv4(ip),generation(g){}
    bool ready() const {return connected && ipv4!=0;}
};
enum class ConnectTarget { None,Saved,Candidate,Disconnect };
struct Effects { bool openPortal=false,closePortal=false,saveCandidate=false; ConnectTarget connect=ConnectTarget::None; };
enum class SubmitResult { Accepted,Busy,Invalid,Unavailable };
class Policy {
    enum class Phase { Idle,SavedConnecting,Trial,Stable,Saving,Rollback };
    Settings settings_; Phase phase_=Phase::Idle;
    bool saved_=false,portal_=false,manual_=false,wasConnected_=false;
    uint32_t offlineAt_=0,phaseAt_=0,portalAt_=0,retryAt_=0,stableGeneration_=0;
    Credentials candidate_{}; Effects pending_;
    static bool elapsed(uint32_t now,uint32_t then,uint32_t limit){return uint32_t(now-then)>=limit;}
    void open(bool manual,uint32_t now){if(!portal_){portal_=true;manual_=manual;portalAt_=now;pending_.openPortal=true;}}
    void close(){portal_=false;manual_=false;pending_.closePortal=true;}
    void fail(uint32_t now){
        candidate_=Credentials{}; phaseAt_=now;
        if(saved_){phase_=Phase::Rollback;pending_.connect=ConnectTarget::Saved;}
        else{phase_=Phase::Idle;manual_=false;pending_.connect=ConnectTarget::Disconnect;}
    }
public:
    explicit Policy(const Settings& settings):settings_(settings){}
    void begin(bool hasSaved,uint32_t now){
        saved_=hasSaved;offlineAt_=phaseAt_=retryAt_=now;
        if(saved_){phase_=Phase::SavedConnecting;pending_.connect=ConnectTarget::Saved;}
        else open(false,now);
    }
    bool portalOpen() const{return portal_;}
    const Credentials& candidate() const{return candidate_;}
    bool busy() const{return phase_==Phase::Trial || phase_==Phase::Stable || phase_==Phase::Saving || phase_==Phase::Rollback;}
    bool requestPortal(uint32_t now){if(portal_ || busy())return false;open(true,now);return true;}
    bool cancelPortal(){if(!portal_ || !manual_ || busy())return false;close();return true;}
    SubmitResult submit(const Credentials& value,uint32_t now){
        if(!portal_)return SubmitResult::Unavailable;
        if(busy())return SubmitResult::Busy;
        if(!validCredentials(value))return SubmitResult::Invalid;
        candidate_=value;phase_=Phase::Trial;phaseAt_=now;pending_.connect=ConnectTarget::Candidate;
        return SubmitResult::Accepted;
    }
    void completeSave(bool ok,uint32_t now){
        if(phase_!=Phase::Saving)return;
        if(!ok){fail(now);return;}
        saved_=true;candidate_=Credentials{};phase_=Phase::Idle;wasConnected_=true;offlineAt_=now;close();
    }
    Effects tick(uint32_t now,const NetworkState& net){
        if(phase_==Phase::Trial){
            if(elapsed(now,phaseAt_,settings_.connectMs))fail(now);
            else if(net.ready() && net.matchesAttempt){phase_=Phase::Stable;phaseAt_=now;stableGeneration_=net.generation;}
        }else if(phase_==Phase::Stable){
            if(!net.ready() || !net.matchesAttempt || net.generation!=stableGeneration_)fail(now);
            else if(elapsed(now,phaseAt_,settings_.stableMs)){phase_=Phase::Saving;pending_.saveCandidate=true;}
        }else if(phase_==Phase::Rollback){
            if(net.ready() && net.matchesAttempt){phase_=Phase::Idle;wasConnected_=true;offlineAt_=now;if(manual_)portalAt_=now;}
            else if(elapsed(now,phaseAt_,settings_.connectMs)){phase_=Phase::Idle;manual_=false;retryAt_=now;}
        }else if(phase_!=Phase::Saving){
            if(net.ready()){
                wasConnected_=true;offlineAt_=now;phase_=Phase::Idle;
                if(portal_ && !manual_ && saved_)close();
            }else{
                if(wasConnected_){offlineAt_=now;wasConnected_=false;}
                if(saved_ && elapsed(now,offlineAt_,settings_.offlineMs))open(false,now);
                if(phase_==Phase::SavedConnecting && elapsed(now,phaseAt_,settings_.connectMs)){phase_=Phase::Idle;retryAt_=now;}
                else if(saved_ && phase_==Phase::Idle && elapsed(now,retryAt_,30000)){phase_=Phase::SavedConnecting;phaseAt_=now;pending_.connect=ConnectTarget::Saved;}
            }
            if(portal_ && manual_ && elapsed(now,portalAt_,settings_.portalMs)){
                if(!net.ready() && elapsed(now,offlineAt_,settings_.offlineMs))manual_=false;
                else close();
            }
        }
        Effects out=pending_;pending_=Effects{};return out;
    }
};
}
#endif
