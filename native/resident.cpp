// SPDX-License-Identifier: MIT
// Supplemental QA for R400. Reuse once-created synchronization objects for 1536 handoffs.
#define X5_TRIAL_LIBRARY
#define X5_EDGES
#define X5_EDGE_PROOF
#define X5_AIR
#include "../gpu26.cpp"
#include "RelayTrial.hpp"
int main(int argc, char **argv){
    try{
        require(argc==2 && !strcmp(argv[1],"--run-vulkan"),"explicit reference run required");
        RelayTrial t;
        t.setup();
        t.link();
        require(t.props.vendorID==0x1002 && t.props.deviceID==0x1900,"wrong device");
        require(t.queue && t.asyncQueue && t.queue!=t.asyncQueue,"queue alias");
        const auto originalDevice=t.d;
        const auto originalFence=t.fence;
        const auto originalSemaphore=t.ready;
        const auto originalBuffer=t.buffer;
        const auto originalGraphics=t.queue,originalCompute=t.asyncQueue;
        const auto originalCommand=t.cb,originalOtherCommand=t.asyncBuffer;
        unsigned direction[2][X5_EDGE_N]={};
        unsigned commands[2]={};
        unsigned flips=0;
        bool prior=false;
        for(unsigned cycle=0;cycle<256;cycle++){
            t.proof={};
            for(unsigned i=0;i<X5_EDGE_N;i++){
                const bool reverse=((cycle^i)&1u)!=0;
                if((cycle || i) && prior!=reverse)++flips;
                prior=reverse;
                unsigned start=t.commands;
                t.relay(i,reverse);
                require(t.d==originalDevice && t.fence==originalFence && t.ready==originalSemaphore &&
                        t.buffer==originalBuffer && t.queue==originalGraphics && t.asyncQueue==originalCompute &&
                        t.cb==originalCommand && t.asyncBuffer==originalOtherCommand,"objects replaced");
                require(t.commands>start && t.commands-start<=8,"bad count");
                ++direction[reverse][i];
                commands[reverse]+=t.commands-start;
            }
            require(t.proof.count==6 && t.commands==24*(cycle+1) && t.made==t.commands,"cycle coverage");
            std::printf("{\"cycle\":%u,\"digests\":[%s]}\n",cycle,t.proof.items);
        }
        for(auto &row:direction)for(unsigned count:row)require(count==128,"direction imbalance");
        require(t.produced==1536 && commands[0]==3072 && commands[1]==3072 && flips==1280,"handoffs");
        OK(vkDeviceWaitIdle(t.d));
        std::printf("{\"device\":\"1002:1900\",\"driver_version\":%u,\"bytes\":%llu,\"transfers\":%u,"
                    "\"graphics_first_indirect\":%u,\"compute_first_indirect\":%u,\"direction_changes\":%u}\n",
                    t.props.driverVersion,(unsigned long long)t.total*t.produced,t.produced,commands[0],commands[1],flips);
        return 0;
    }catch(const std::exception &e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
