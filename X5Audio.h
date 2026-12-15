#pragma once
#include <stdint.h>
#include <stddef.h>
static inline unsigned x5_channels(uint32_t buffers,size_t bytes,size_t prefix,size_t stride){
    return bytes>=prefix && stride && buffers<=(bytes-prefix)/stride;
}
static inline unsigned x5_audio_rate(double rate){
    return rate>=8000 && rate<=768000?(unsigned)(rate+0.5):0;
}
