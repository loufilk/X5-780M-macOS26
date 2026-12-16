// SPDX-License-Identifier: MIT
// Windows Vulkan reference only. No macOS framework or Darwin driver loaded.
#define X5_TRIAL_LIBRARY
#define X5_EDGES
#define X5_AIR
#include "../gpu26.cpp"
int main(){
    try{
        EdgeTrial t;t.start();
        for(unsigned i=0;i<X5_EDGE_N;i++)t.grid(i);
#ifdef X5_PLUGIN_QUEUE
        require(t.commands==78 && t.made==24 && !x5_plugin_edges_close(),"plugin edge coverage");
#else
        require(t.commands==24 && t.made==24,"edge coverage");
#endif
        std::printf("{\"grids\":%u,\"variants\":%u,\"dispatches\":%u,\"positions\":9641,"
                    "\"bytes\":%u,\"dedicated\":%s}\n",X5_EDGE_N,t.made,t.commands,
                    X5_EDGE_N*t.total,t.dedicated()?"true":"false");
        return 0;
    }catch(const std::exception &e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
