// SPDX-License-Identifier: MIT
#pragma once
#include "X5Edge.h"
#include "X5Relay.h"
#include <algorithm>
#include <vector>
namespace edges {
static void check(){
    assert(strstr(x5_edge_source,"x5edge("));
    assert(strstr(x5_relay_source,"x5relay("));
    unsigned active=0,valid=0,mutations=0,uniform=0;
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
        std::vector<uint32_t> staging(65536,0xa5a5a5a5);
        memcpy(staging.data(),data.data(),X5_EDGE_BYTES);
        assert(!x5_relay_seed(nullptr,4*staging.size(),i));
        assert(!x5_relay_seed(staging.data(),X5_RELAY_OFFSET+159,i));
        assert(!x5_relay_seed(staging.data(),4*staging.size(),6));
        assert(x5_relay_seed(staging.data(),4*staging.size(),i));
        auto packet=staging.data()+X5_RELAY_OFFSET/4;
        assert(!x5_relay_packet(packet,160,i));
        for(unsigned m=0;m<8;m++){
            auto out=packet+8+4*m;
            for(unsigned a=0;a<3;a++){
                for(unsigned pos=0;pos<n[a];pos+=l[a])
                    out[a]+=((pos+l[a]>n[a])==bool(m&(1u<<a)));
            }
            if(out[0] && out[1] && out[2])++valid;
            out[3]=0x58350000u|m;
        }
        X5EdgeShape part{};
        size_t offset=0;
        assert(!x5_uniform(X5_EDGE_N,&part,&offset) && !x5_uniform(i,nullptr,&offset));
        assert(x5_uniform(i,&part,&offset));
        assert(offset>=X5_RELAY_OFFSET+32 && offset+12<=X5_RELAY_OFFSET+160 && !(offset&15));
        for(unsigned a=0;a<3;a++)
            assert(part.local[a]*staging[offset/4+a]==part.grid[a]);
        uniform+=part.grid[0]*part.grid[1]*part.grid[2];
        assert(x5_shape_match(data.data(),X5_EDGE_BYTES,&part)==(i==2 || i==3));
        for(unsigned a=0;a<3;a++){
            auto bad=part;bad.local[a]=0;
            assert(!x5_shape_match(data.data(),X5_EDGE_BYTES,&bad));
            bad=part;bad.grid[a]=UINT32_MAX;
            assert(!x5_shape_match(data.data(),X5_EDGE_BYTES,&bad));
        }
        for(unsigned bit=0;bit<1280;++bit){
            packet[bit/32]^=1u<<(bit%32);
            assert(!x5_relay_packet(packet,160,i));
            packet[bit/32]^=1u<<(bit%32);++mutations;
        }
        assert(x5_relay_match(staging.data(),4*staging.size(),i));
        for(unsigned w:{X5_EDGE_BYTES/4u,X5_RELAY_OFFSET/4u-1,(X5_RELAY_OFFSET+160u)/4u,65535u}){
            staging[w]^=1u;assert(!x5_relay_match(staging.data(),4*staging.size(),i));staging[w]^=1u;
        }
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
    assert(uniform==5079);
    puts("Six indirect selections, 5079 uniform positions");
    assert(valid==24 && mutations==7680);
    puts("48 GPU argument records, 24 active, 7680 bit changes rejected");
    printf("Six 3D reference grids, %u positions and 30 substituted shapes rejected\n",active);
}
}
