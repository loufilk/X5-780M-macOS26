// SPDX-License-Identifier: MIT
#pragma once
#include <cstdint>
#include <cstddef>
#include <cstring>
#include "../X5Planes.h"

namespace x5codec {
constexpr unsigned width=640,height=480,frames=3;
inline unsigned gray(unsigned i,unsigned x){
    // Values in video range, far enough apart to allow lossy compression.
    constexpr unsigned levels[]={44,122,202};
    return levels[(i+unsigned(x>=width/2))%3];
}
inline bool surface(void *base,size_t stride,unsigned rows,unsigned samples,
                    unsigned bits,unsigned plane,unsigned frame,bool write){
    if(!base || frame>=frames || !x5_yuv_plane(width,height,bits,plane,samples,rows,stride))
        return false;
    const unsigned step=bits==10?2:1;
    for(unsigned y=0;y<rows;y++){
        auto row=static_cast<uint8_t *>(base)+y*stride;
        if(write)std::memset(row,0,stride);
        for(unsigned x=0;x<width;x++){
            const unsigned level=plane?128:gray(frame,x);
            auto addr=row+x*step;
            if(write){
                addr[0]=step==1?uint8_t(level):0;
                if(step==2)addr[1]=uint8_t(level);
            }else if((x%64)==32 && (y%32)==16){
                unsigned actual=addr[step-1];
                if(actual+18<level || actual>level+18)return false;
            }
        }
    }
    return true;
}
}
