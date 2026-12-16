// SPDX-License-Identifier: MIT
#pragma once
#include "X5Edge.h"
#include <algorithm>
#include <vector>
namespace edges {
static void check(){
    assert(strstr(x5_edge_source,"x5edge("));
    unsigned active=0;
    for(unsigned i=0;i<X5_EDGE_N;i++){
        // Independent reference: iterate threadgroups rather than decoding offsets.
        auto &s=x5_edge_shapes[i];
        auto n=s.grid,l=s.local;
        std::vector<uint32_t> data(X5_EDGE_BYTES/4+1,0xa5a5a5a5);
        auto pack=[](unsigned a,unsigned b,unsigned c){return a+32*b+1024*c;};
        auto grid=pack(n[0],n[1],n[2]);
        auto gridCount=pack(1+(n[0]-1)/l[0],1+(n[1]-1)/l[1],1+(n[2]-1)/l[2]);
        for(unsigned z=0;z<n[2];z+=l[2])
        for(unsigned y=0;y<n[1];y+=l[1])
        for(unsigned x=0;x<n[0];x+=l[0]){
            auto w=std::min(l[0],n[0]-x),h=std::min(l[1],n[1]-y),d=std::min(l[2],n[2]-z);
            for(unsigned k=0;k<d;k++)for(unsigned j=0;j<h;j++)for(unsigned t=0;t<w;t++){
                auto row=data.data()+64+4*(x+t+32*(y+j+18*(z+k)));
                row[0]=pack(x+t,y+j,z+k);row[1]=pack(x/l[0],y/l[1],z/l[2]);
                row[2]=pack(t,j,k)+32768*pack(w,h,d);row[3]=grid+32768*gridCount;
                ++active;
            }
        }
        assert(x5_edge_match(data.data(),4*data.size(),i));
        assert(!x5_edge_match(data.data(),X5_EDGE_BYTES-1,i));
        for(unsigned other=0;other<X5_EDGE_N;other++)if(other!=i)
            assert(!x5_edge_match(data.data(),4*data.size(),other));
        for(size_t j=0;j<data.size();j+=97){
            data[j]^=0x80000000;
            assert(!x5_edge_match(data.data(),4*data.size(),i));
            data[j]^=0x80000000;
        }
        for(size_t j:{size_t(0),size_t(64),size_t(65),size_t(66),size_t(67),data.size()-1}){
            data[j]^=1;
            assert(!x5_edge_match(data.data(),4*data.size(),i));
            data[j]^=1;
        }
    }
    printf("Six 3D reference grids, %u positions and 30 substituted shapes rejected\n",active);
}
}
