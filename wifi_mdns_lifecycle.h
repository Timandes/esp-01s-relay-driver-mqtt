#ifndef WIFI_MDNS_LIFECYCLE_H
#define WIFI_MDNS_LIFECYCLE_H
#include <lwip/igmp.h>
namespace provisioning {
inline void leaveAccessPointMdnsGroup(){
    if(!(wifi_get_opmode() & SOFTAP_MODE))return;
    ip4_addr_t group;IP4_ADDR(&group,224,0,0,251);
    for(auto* interface=netif_list;interface;interface=interface->next){
        if(interface->num!=SOFTAP_IF)continue;
        // LEAmDNS skips down interfaces when leaving groups. Drain the AP
        // membership while its driver is alive, before mode() can yield.
        // IGMP use is an 8-bit reference count; bound even a damaged group.
        for(unsigned refs=0;refs<256 && igmp_lookfor_group(interface,&group);++refs)
            if(igmp_leavegroup_netif(interface,&group)!=ERR_OK)break;
    }
}
}
#endif
