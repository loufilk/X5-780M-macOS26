// Decode firmware headers from a private, pre-hashed directory. Never use a device.
#include "X5Firmware.hpp"
#include <vector>
#include <algorithm>
#include <fstream>
#include <cstdio>
#include <string>
using namespace x5fw;
static std::vector<uint8_t> bytes(const std::string &name){
    std::ifstream in(name,std::ios::binary|std::ios::ate);
    if(!in || in.tellg()<=0 || in.tellg()>4*1024*1024) return {};
    std::vector<uint8_t> v(static_cast<size_t>(in.tellg()));
    in.seekg(0);
    return in.read(reinterpret_cast<char*>(v.data()),v.size())?v:std::vector<uint8_t>{};
}
int main(int argc,char **argv){
    if(argc!=2)return 1;
    std::string dir=std::string(argv[1])+"/";
    std::vector<uint8_t> files[kFwFileCount];
    uint64_t sizes[kFwFileCount]={};
    const uint8_t *bins[kFwFileCount]={};
    for(unsigned i=0;i<kFwFileCount;i++){
        static const char *names[]={"gc_11_0_1_pfp.bin","gc_11_0_1_me.bin","gc_11_0_1_mec.bin","sdma_6_0_1.bin","gc_11_0_1_mes_2.bin","gc_11_0_1_mes1.bin","gc_11_0_1_imu.bin","gc_11_0_1_rlc.bin"};
        files[i]=bytes(dir+names[i]);
        bins[i]=files[i].data();sizes[i]=files[i].size();
    }
    auto toc=bytes(dir+"psp_13_0_4_toc.bin");
    uint32_t offset=0,len=0;
    if(!toc_payload(toc.data(),toc.size(),offset,len) || offset!=256 || len!=2304)return 3;
    FwLoad plan[kMaxFwLoads]={};
    const auto count=fw_plan(bins,sizes,plan);
    if(count!=17)return 4;
    std::vector<uint8_t> staging(16<<20);
    for(unsigned i=0;i<count;i++){
        const auto &x=plan[i];
        const auto file=unsigned(x.file);
        if(file>=kFwFileCount || !x.size || x.size>staging.size() ||
           x.dst>staging.size()-x.size || x.offset>sizes[file] || x.size>sizes[file]-x.offset)return 5;
        for(unsigned j=0;j<i;j++){
            const auto &y=plan[j];
            if(x.fw_type==y.fw_type || (y.dst<x.dst+x.size && x.dst<y.dst+y.size))return 6;
        }
        std::copy_n(bins[file]+x.offset,x.size,staging.data()+x.dst);
        std::printf("%u %u %u %u %u\n",file,x.offset,x.size,x.fw_type,x.dst);
    }
    for(unsigned i=0;i<kFwFileCount;i++){
        const auto old=sizes[i];sizes[i]=15;
        if(fw_plan(bins,sizes,plan))return 7;
        sizes[i]=old;
    }
    return 0;
}
