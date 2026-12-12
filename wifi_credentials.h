#ifndef WIFI_CREDENTIALS_H
#define WIFI_CREDENTIALS_H
#include <cstdint>
#include <cstring>
namespace provisioning {
struct Credentials { char ssid[33]; char password[65]; };
inline bool validCredentials(const Credentials& c) {
    const char* s=static_cast<const char*>(std::memchr(c.ssid,0,sizeof(c.ssid)));
    const char* p=static_cast<const char*>(std::memchr(c.password,0,sizeof(c.password)));
    if(!s || !p || s==c.ssid) return false;
    const size_t n=static_cast<size_t>(p-c.password);
    if(n==0) return true;
    if(n==64) {
        for(size_t i=0;i<n;++i) if(!((c.password[i]>='0' && c.password[i]<='9') ||
            (c.password[i]>='a' && c.password[i]<='f') || (c.password[i]>='A' && c.password[i]<='F'))) return false;
        return true;
    }
    if(n<8) return false;
    for(size_t i=0;i<n;++i) if(static_cast<unsigned char>(c.password[i])<32 || static_cast<unsigned char>(c.password[i])>126) return false;
    return true;
}
}
#endif
