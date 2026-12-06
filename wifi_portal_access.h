#ifndef WIFI_PORTAL_ACCESS_H
#define WIFI_PORTAL_ACCESS_H
#include <cstring>
#include <initializer_list>
namespace provisioning {
inline bool validApPassword(const char* value){
    if(!value)return false;
    size_t n=0;
    for(;value[n];++n)if(n>=63 || static_cast<unsigned char>(value[n])<32 || static_cast<unsigned char>(value[n])>126)return false;
    return n>=8;
}
inline bool portalRouteAllowed(bool apInterface,bool associated,const char* uri,bool post){
    if(!apInterface || !associated)return false;
    if(post)return std::strcmp(uri,"/wifisave")==0 || std::strcmp(uri,"/cancel")==0;
    for(const char* route : {"/","/wifi","/0wifi","/status","/generate_204","/hotspot-detect.html","/ncsi.txt","/connecttest.txt","/redirect","/fwlink"})
        if(std::strcmp(uri,route)==0)return true;
    return false;
}
}
#endif
