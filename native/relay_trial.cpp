// SPDX-License-Identifier: MIT
// Windows proprietary Vulkan, offscreen. No hardware-specific command packets.
#define X5_TRIAL_LIBRARY
#define X5_EDGES
#define X5_AIR
#define X5_EDGE_PROOF
#include "../gpu26.cpp"
#include "RelayTrial.hpp"
int main(int argc,char **argv){
    try{
        require(argc==2 && !strcmp(argv[1],"--arguments"),"explicit reference operation required");
        RelayTrial t;t.setup();t.switchEngine();
        for(unsigned i=0;i<X5_EDGE_N;i++)t.arguments(i);
        require(t.produced==6,"incomplete producer test");
        std::printf("{\"engine\":\"%s\",\"records\":48,\"bytes\":%u}\n",
                    t.dedicated()?"compute":"graphics",t.total*t.produced);
        return 0;
    }catch(const std::exception &e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
