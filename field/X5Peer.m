// SPDX-License-Identifier: MIT
// Passive AWDL evidence. No SSID, address, interface index or peer names leave this process.
#include <sys/socket.h>
#include <ifaddrs.h>
#include <net/if.h>
#include <net/if_dl.h>
#include <netinet/in.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>

typedef struct {
    unsigned flags,index,tx,rx;
    int local;
} Snapshot;
static int sample(Snapshot *s){
    struct ifaddrs *head=NULL;
    if(getifaddrs(&head))return 0;
    int valid=1;
    for(const struct ifaddrs *it=head;it;it=it->ifa_next){
        if(!it->ifa_name || strcmp(it->ifa_name,"awdl0") || !it->ifa_addr)continue;
        const struct sockaddr *p=it->ifa_addr;
        if(p->sa_family==AF_LINK && it->ifa_data && p->sa_len>=sizeof(struct sockaddr_dl)){
            if(s->index){valid=0;break;}
            s->flags=it->ifa_flags;
            s->index=((const struct sockaddr_dl *)p)->sdl_index;
            const struct if_data *info=it->ifa_data;
            s->tx=info->ifi_opackets;s->rx=info->ifi_ipackets;
        }else if(p->sa_family==AF_INET6 && p->sa_len>=sizeof(struct sockaddr_in6)){
            const struct sockaddr_in6 *v6=(const struct sockaddr_in6 *)p;
            s->local|=!!IN6_IS_ADDR_LINKLOCAL(&v6->sin6_addr);
        }
    }
    if(head)freeifaddrs(head);
    return valid;
}
static const char *flag(int x){return x?"true":"false";}
int main(void){
    Snapshot a={0},b={0};
    if(!sample(&a) || sleep(3) || !sample(&b))return 3;
    int continuous=a.index && a.index==b.index && a.tx<=b.tx && a.rx<=b.rx;
    printf("{\"present\":%s,\"up\":%s,\"running\":%s,\"local_v6\":%s,"
           "\"continuous\":%s,\"tx\":%s,\"rx\":%s}\n",
           flag(b.index),flag(b.flags&IFF_UP),flag(b.flags&IFF_RUNNING),flag(b.local),
           flag(continuous),flag(continuous && b.tx>a.tx),flag(continuous && b.rx>a.rx));
    return 0;
}
