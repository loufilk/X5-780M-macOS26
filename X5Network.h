#pragma once
#include <stdint.h>
// bit 0 link active, bit 1 usable IPv4, bit 2 usable IPv6
static inline unsigned x5_address(unsigned flags,const uint8_t *p,unsigned bytes){
    if(!(flags&1) || !p)return flags;
    if(bytes==4 && p[0] && p[0]!=127 && p[0]<224 && !(p[0]==169 && p[1]==254))return flags|2;
    if(bytes==16 && (p[0]&0xe0)==0x20)return flags|4;
    return flags;
}

// Scope status to the matching hardware. This reports no network identity.
typedef struct {unsigned providers,driver,interface_seen,state;} X5NetReport;
static inline int x5_port(unsigned vendor,unsigned device){
    if(vendor==0x14c3 && device==0x7922)return 1;
    if(vendor==0x1f0a && device==0x6801)return 2;
    return 0;
}
static inline int x5_net_unambiguous(X5NetReport a,X5NetReport b,unsigned usb,unsigned legacy,unsigned modern){
    return a.providers<=1 && b.providers<=1 && usb<=1 && !(legacy && modern) &&
           (usb || !(legacy || modern));
}
