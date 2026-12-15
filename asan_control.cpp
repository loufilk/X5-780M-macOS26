#include "X5Asan.h"
// Memory-only control for the Windows sanitizer replay. No GPU or codec.
#include <cstdio>
#include <vector>
#include <cstring>
#include <cstdint>
static volatile uint32_t sum;
int main(){
    if(!x5_test_boundary())return 9;
    uint32_t expected=0;
    for(unsigned cycle=0;cycle<6;cycle++){
        std::vector<uint8_t> arena(32u<<20);
        for(unsigned frame=0;frame<160;frame++){
            std::vector<uint8_t> temp(1920*1080*3/2+128);
            std::memset(temp.data(),(cycle+frame)&255,temp.size());
            sum+=temp[(cycle+frame)%128];
            arena[frame]=temp[4];
            expected+=cycle+frame;
        }
        sum+=arena[cycle];
        expected+=cycle*2;
    }
    std::printf("allocation checksum %u\n",unsigned(sum));
    return sum==expected?0:1;
}
