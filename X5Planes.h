#pragma once
#include <stdint.h>
#include <stddef.h>
static inline int x5_yuv_plane(size_t w,size_t h,unsigned depth,unsigned plane,
                               size_t samples,size_t rows,size_t pitch){
    if(!w || !h || (w|h)&1 || plane>1 || (depth!=8 && depth!=10))return 0;
    const size_t unit=depth==10?2:1;
    return w<=SIZE_MAX/unit && samples==w/(plane+1) && rows==h/(plane+1) &&
        pitch>=w*unit && pitch<=SIZE_MAX/rows;
}
