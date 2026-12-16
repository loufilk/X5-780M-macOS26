// SPDX-License-Identifier: MIT
// Windows Vulkan reference or mock RADV. No macOS framework or Darwin driver loaded.
#define X5_TRIAL_LIBRARY
#define X5_EDGES
#ifndef X5_MOCK
#define X5_EDGE_PROOF
#endif
#define X5_AIR
#include "../gpu26.cpp"
#ifdef X5_MOCK
int wmain(int argc,wchar_t **argv){
#else
int main(){
#endif
    try{
        EdgeTrial t;
#ifdef X5_MOCK
        t.open(argc,argv);
#endif
        t.start();
        for(unsigned i=0;i<X5_EDGE_N;i++)t.grid(i);
#ifdef X5_PLUGIN_QUEUE
        require(t.commands==78 && t.made==24 && !x5_plugin_edges_close(),"plugin edge coverage");
#else
        require(t.commands==24 && t.made==24,"edge coverage");
#endif
#ifdef X5_MOCK
        require(t.recorded==X5_EDGE_N,"edge fixture submission count");
        std::printf("{\"hardware\":false,\"untouched\":true,\"grids\":6,\"variants\":24,\"dispatches\":78}\n");
#else
        std::printf("{\"grids\":%u,\"variants\":%u,\"dispatches\":%u,\"positions\":9641,"
                    "\"bytes\":%u,\"dedicated\":%s,\"grid_sha256\":[%s]}\n",X5_EDGE_N,t.made,t.commands,
                    X5_EDGE_N*t.total,t.dedicated()?"true":"false",t.proof.items);
#endif
        return 0;
    }catch(const std::exception &e){std::fprintf(stderr,"%s\n",e.what());return 1;}
}
