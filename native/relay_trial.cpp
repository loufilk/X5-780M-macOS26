// SPDX-License-Identifier: MIT
// Windows proprietary Vulkan or in-process RADV test harness, offscreen. No hardware-specific command packets.
#define X5_TRIAL_LIBRARY
#define X5_EDGES
#define X5_AIR
#ifndef X5_MOCK
#define X5_EDGE_PROOF
#endif
#include "../gpu26.cpp"
#include "RelayTrial.hpp"
#ifdef X5_MOCK
#ifdef X5_RELAY_INSPECT
extern "C" void x5_bind_target(void *);
#endif
int wmain(int argc,wchar_t **argv){
    try{
        RelayTrial t;t.open(argc,argv);t.setup();t.link();
#ifdef X5_RELAY_INSPECT
        x5_bind_target(t.ptr);
#endif
        bool compute=getenv("X5_RELAY_REVERSE")!=nullptr;
        for(unsigned i=0;i<X5_EDGE_N;i++)t.relay(i,compute);
#ifdef X5_RELAY_INSPECT
        x5_bind_target(nullptr);
#endif
        require(t.recorded==6 && t.produced==6 && t.made==24 && t.commands==24,"incomplete mock relay");
        std::printf("{\"hardware\":false,\"untouched\":true,\"relays\":6,\"indirect\":24}\n");
#else
int main(int argc,char **argv){
    try{
        const bool compute=argc==2 && !strcmp(argv[1],"--compute-first");
        const bool chain=compute || (argc==2 && !strcmp(argv[1],"--graphics-first"));
        require(chain || (argc==2 && !strcmp(argv[1],"--arguments")),"explicit reference operation required");
        RelayTrial t;t.setup();
        if(chain){
            t.link();
            for(unsigned i=0;i<X5_EDGE_N;i++)t.relay(i,compute);
            require(t.produced==6 && t.made==24 && t.commands==24 && t.proof.count==6,"incomplete relay");
            std::printf("{\"producer\":\"%s\",\"indirect\":%u,\"bytes\":%u,\"grid_sha256\":[%s]}\n",
                        compute?"compute":"graphics",t.commands,t.total*t.produced,t.proof.items);
            return 0;
        }
        t.switchEngine();
        for(unsigned i=0;i<X5_EDGE_N;i++)t.arguments(i);
        require(t.produced==6,"incomplete producer test");
        std::printf("{\"engine\":\"%s\",\"records\":48,\"bytes\":%u}\n",
                    t.dedicated()?"compute":"graphics",t.total*t.produced);
#endif
        return 0;
    }catch(const std::exception &e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
