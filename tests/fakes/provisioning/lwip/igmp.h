#pragma once
#include <cstdint>
#include <cassert>
struct ip4_addr_t{uint32_t addr;};
#define IP4_ADDR(p,a,b,c,d) ((p)->addr=uint32_t(a)|(uint32_t(b)<<8)|(uint32_t(c)<<16)|(uint32_t(d)<<24))
struct igmp_group {igmp_group* next;ip4_addr_t group_address;unsigned use;unsigned timer;};
struct netif {netif* next;unsigned num;igmp_group* groups;};
static netif* netif_list=nullptr;
static const int ERR_OK=0;
inline igmp_group* igmp_lookfor_group(netif* n,const ip4_addr_t* a){for(auto* g=n->groups;g;g=g->next)if(g->use && g->group_address.addr==a->addr)return g;return nullptr;}
inline int igmp_leavegroup_netif(netif* n,const ip4_addr_t* a){assert(WiFi.ap);auto* g=igmp_lookfor_group(n,a);if(!g)return -1;if(--g->use==0)g->timer=0;return 0;}
