// SPDX-License-Identifier: MIT
#include <cassert>
#include <cstdio>
#include <cstdint>
#include "X5Metal.h"
struct MTLSize {uint64_t width,height,depth;};
struct Indirect {
    static constexpr bool YES=true,NO=false;
    static constexpr unsigned _cmd=7;
    bool _armed=false,_isCompute=false,_x5ExactThreads=false;
    unsigned _x5Invalid=0;
    MTLSize _grid{},_tg{};
    #include "Indirect.inc"
};
int main(){
    const uint64_t counts[]={0,1,3,31,32,33,257,UINT32_MAX,UINT64_C(1)<<32,UINT64_MAX};
    const uint64_t sizes[]={0,1,2,3,32,64,1024,UINT32_MAX,UINT64_MAX};
    unsigned runs=0;
    for(auto n:counts)for(auto l:sizes)for(unsigned axis=0;axis<3;axis++)
        for(unsigned exact=0;exact<2;exact++){
            Indirect r;
            MTLSize grid{axis?7:n,axis==1?n:9,axis==2?n:11};
            MTLSize local{axis?4:l,axis==1?l:5,axis==2?l:6};
            if(exact)r.Threads(grid,local);else r.Threadgroups(grid,local);
            const bool valid=n && l && n<=UINT32_MAX && l<=UINT32_MAX && (exact || n*l<=UINT32_MAX);
            assert(r._armed==valid && r._x5Invalid==(n && !valid?7u:0u));
            if(valid){
                assert(r._isCompute && r._x5ExactThreads==exact);
                assert(r._grid.width==grid.width && r._grid.height==grid.height && r._grid.depth==grid.depth);
                assert(r._tg.width==local.width && r._tg.height==local.height && r._tg.depth==local.depth);
            }
            ++runs;
        }
    assert(runs==540);
    puts("540 indirect dispatch shapes preserved exact thread counts or rejected invalid dimensions");
}
