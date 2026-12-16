// SPDX-License-Identifier: MIT
// Test-only synchronous responder. Matching header offsets come from the pinned AMD ABI.
#include "mes_v11_api_def.h"
#include "X5Gart.h"
#include "X5Cp.h"
extern "C" int x5_mes_entry(int,char **);
struct MesHost {
    PhxBringup &gpu;
    Memory regs{0x10000*4};
    unsigned fault=0,bursts=0,registers=0;
    unsigned packets=0,probes=0,adoptions=0,writes=0,closed=0;
    unsigned timeChecks=0;
    unsigned proofSamples=0,scratchSamples=0;
    unsigned invalidProbes=0;
    unsigned invalidClears=0,invalidSignals=0;
    unsigned invalidFrames=0,fenceSamples=0,statusSamples=0;
    IOAccelPhxNativeClient reader;
    unsigned vramReads=0,tableReads=0;
    explicit MesHost(PhxBringup &g):gpu(g),reader(g){reader.privileged=true;}
    int readVram(const uint64_t *in,unsigned n,void *out,size_t *size){
        IOExternalMethodArguments args{};
        args.scalarInputCount=n;args.scalarInput=in;
        args.structureOutput=out;args.structureOutputSize=uint32_t(*size);
        const bool previous=gpu.debug;
        gpu.debug=true;
        auto r=reader.route(PHXN_SEL_DBG_VRAM_READ,args);
        if(!r && (fault==33 || fault==34) && in[0]==0x2520000ull+(fault-33)*64ull)
            *static_cast<uint32_t *>(out)=fault==33?0xfeedf00du:0x6f7a6f7au;
        if(!r && packets && fault>=64 && fault<=75 && (fault-64)%4+1==packets){
            if(in[0]==0x2511020){
                ++fenceSamples;
                if((fault<68 && fenceSamples<=400) || (fault>=68 && fault<72 && fenceSamples==2))
                    static_cast<uint32_t *>(out)[1]=1;
            }
            if(in[0]==0x2511040 && ++statusSamples==2 && fault>=72)
                *static_cast<uint32_t *>(out)=0;
        }
        if(!r && fault>=76 && fault<=83 && probes==1+fault%2 && in[0]==0x2520000ull+64*(fault%2)){
            ++proofSamples;
            if((fault<78 && proofSamples<=50) || (fault>=78 && fault<80 && proofSamples==2))
                *static_cast<uint32_t *>(out)=0;
        }
        gpu.debug=previous;
        *size=args.structureOutputSize;
        ++vramReads;
        return r;
    }
    void scheduler(uint64_t next){
        auto &v=*gpu.fbAper;
        const uint32_t wb=0x2511000;
        assert(packets<4 && next==(packets+1)*128 && read64(v,wb+16)==next);
        const auto start=0x2510000+512*packets;
        const auto &first=v.at(start);
        union MES_API_HEADER header{};
        memcpy(&header,&first,4);
        unsigned opcode[]={MES_SCH_API_SET_HW_RSRC,MES_SCH_API_QUERY_SCHEDULER_STATUS,
                           MES_SCH_API_ADD_QUEUE,MES_SCH_API_ADD_QUEUE};
        assert(header.type==MES_API_TYPE_SCHEDULER && header.opcode==opcode[packets] && header.dwsize==64);
        unsigned status=offsetof(union MESAPI__QUERY_MES_STATUS,api_status);
        if(!packets){
            union MESAPI_SET_HW_RESOURCES res{};
            memcpy(&res,&first,sizeof(res));
            assert(res.vmid_mask_mmhub==0xff00 && res.vmid_mask_gfxhub==0xff00 &&
                   res.gfx_hqd_mask[0]==2 && res.sdma_hqd_mask[0]==0xfc && !res.oversubscription_timer);
            for(unsigned j=0;j<4;++j)assert(res.compute_hqd_mask[j]==12);
            assert(regs.at(0x305c*4)==0 && regs.at(0x305d*4)==0x450 &&
                   regs.at(0x305a*4)==0x458 && regs.at(0x305b*4)==0x7f8 &&
                   regs.at(0x30ae*4)==7 && regs.at(0x304b*4)==1);
            status=offsetof(union MESAPI_SET_HW_RESOURCES,api_status);
        }
        if(packets>=2){
            union MESAPI__ADD_QUEUE add{};
            memcpy(&add,&first,sizeof(add));
            assert(add.map_legacy_kq && add.doorbell_offset==(packets==2?6:0x116));
            assert(add.queue_type==(packets==2?MES_QUEUE_TYPE_COMPUTE:MES_QUEUE_TYPE_GFX));
            status=offsetof(union MESAPI__ADD_QUEUE,api_status);
        }
        assert(read64(v,start+status)==gpu.fbMcBase+wb+64 && read64(v,start+status+8)==1);
        union MESAPI__QUERY_MES_STATUS query{};
        memcpy(&query,&v.at(start+256),sizeof(query));
        assert(query.header.opcode==MES_SCH_API_QUERY_SCHEDULER_STATUS && query.header.dwsize==64);
        assert(query.api_status.api_completion_fence_addr==gpu.fbMcBase+wb+32);
        assert(query.api_status.api_completion_fence_value==packets+1);
        v.at(wb+64)=1;v.at(wb+32)=++packets;
        if(fault==4+packets)v.at(wb+36)=1;
        if(fault==8+packets)v.at(wb+68)=1;
    }
    void probe(unsigned index,uint64_t next){
        auto &v=*gpu.fbAper;
        const auto wb=index?0x2574000:0x2541000;
        const auto start=index?0x2570000+960*4:0x2540000;
        const auto dest=0x2520000+index*64;
        const auto scratch=0xc040+index;
        assert(index==probes && packets==3+index && next==(index?968:8) && read64(v,wb+16)==next);
        assert(v.at(start)==0xc0017900 && v.at(start+4)==0x40+index && v.at(start+8)==0xdeadbeef);
        assert(v.at(start+12)==0xc0033700 && v.at(start+16)==0x00100500);
        const auto va=read64(v,start+20);
        assert(va==X5_GART_VA+dest && v.at(start+28)==(index?0x6f7a6f7au:0xfeedf00du));
        const auto pt=read64(regs,(0x1260+0x16f3)*4);
        assert((pt&4095)==1 && (pt&~4095ull)==gpu.fbPhys+X5_GART_PT);
        const auto idx=(va-X5_GART_VA)>>12;
        assert(idx<X5_GART_ENTRIES);
        const auto pte=read64(v,(pt&~4095ull)-gpu.fbPhys+8*idx);
        const uint64_t translated=((pte&~4095ull)|(va&4095))-gpu.fbPhys;
        assert((pte&4095)==0x71 && translated==uint64_t(dest));
        assert(!v.at(dest) && regs.at(scratch*4)==0xcafedead);
        gpu.scratch[index]=regs.at(scratch*4)=v.at(start+8);
        v.at(translated)=v.at(start+28);++probes;
        if(fault==12+probes)v.at(dest)=0;
        if(fault==14+probes)regs.at(scratch*4)=0;
    }
    int scalar(unsigned sel,const uint64_t *in,unsigned n,uint64_t *out,unsigned *size){
        auto &g=gpu;
        IOExternalMethodArguments a{};
        a.scalarInputCount=n;a.scalarInput=in;
        a.scalarOutputCount=size?*size:0;a.scalarOutput=out;
        switch(sel){
        case 0:
            assert(n==2 && in[0]==1 && in[1]==0x100 && *size==4);
            if(auto rc=reader.route(sel,a))return rc;
            if(fault==1)out[1]=33;
            return 0;
        case X5_SEL_LAYOUT:
            assert(n==1 && *size==4 && in[0]==X5_LAYOUT_V1);
            if(auto rc=reader.route(sel,a))return rc;
            if(fault==2)out[3]=0;
            return 0;
        case X5_SEL_MES:
            assert(n==2 && *size==X5_MES_WORDS && in[0]==X5_MES_V1);
            return reader.route(sel,a);
        }
        assert(g.x5Mes.held(&reader));
        switch(sel){
        case 108:
            assert(n==2 && *size==1 && in[0]<0x10000 && in[1]<=UINT32_MAX);
            if(fault==3 && in[0]==0x1260+0x16ab+17)regs.at((0x1260+0x16bd+17)*4)=UINT32_MAX;
            else if(in[0]==0x1260+0x16ab+17)regs.at((0x1260+0x16bd+17)*4)=1;
            g.setupWrite=true;
            if(auto rc=reader.route(sel,a)){g.setupWrite=false;return rc;}
            g.setupWrite=false;
            assert(out[0]==in[1] && regs.at(in[0]*4)==in[1]);
            if(fault==4 && in[0]==0xc807)out[0]=regs.at(in[0]*4)=0;
            if(x5_cp_slot(uint32_t(in[0]))>=0){
                assert(!packets && !probes && !adoptions);
                assert(g.cp[x5_cp_slot(uint32_t(in[0]))]==in[1]);
                if(fault>=52 && fault<58 && in[0]==x5_cp[fault-52].dword)out[0]^=1;
            }
            ++writes;++registers;return 0;
        case 109:
            assert(false && "unexpected single dword upload");
            assert(n==2 && in[0]>=X5_GART_PT && in[0]<0x2590000 && in[1]<=UINT32_MAX);
            g.fbAper->at(in[0])=uint32_t(in[1]);++writes;return 0;
        case 110:
            assert(n==3 && !in[2]);
            if(!fault){
                const auto db=read64(g.db,in[0]);
                const unsigned sent=g.x5Mes.schedule.signals;
                auto bad=[&](uint64_t off,uint64_t value){
                    uint64_t args[]={off,uint32_t(value),value>>32};
                    a.scalarInput=args;
                    assert(reader.route(sel,a)==kIOReturnBadArgument && !g.gpuLock->held);
                    assert(read64(g.db,in[0])==db && g.x5Mes.schedule.signals==sent);
                    ++invalidSignals;
                };
                for(unsigned i=0;i<64;i++){
                    bad(in[0]^(1ull<<i),in[1]);
                    bad(in[0],in[1]^(1ull<<i));
                    unsigned at=in[0]==0x58?0x2511010:in[0]==24?0x2541010:0x2574010;
                    auto &word=g.fbAper->at(at+4*(i/32));
                    word^=1u<<(i%32);
                    bad(in[0],in[1]);
                    word^=1u<<(i%32);
                }
                a.scalarInput=in;
            }
            if(auto rc=reader.route(sel,a))return rc;
            assert(read64(g.db,in[0])==in[1]);
            if(!fault){
                assert(reader.route(sel,a)==kIOReturnBadArgument);
                ++invalidSignals;
            }
            if(in[0]==0x58)scheduler(in[1]);
            else {assert(in[0]==24 || in[0]==0x458);probe(in[0]==0x458,in[1]);}
            return 0;
        case 112:
            assert(n==6 && x5_queue(in) && adoptions<probes);
            ++adoptions;return reader.route(sel,a);
        default:assert(false);return 1;
        }
    }
    void verify(){
        assert(closed==1 && gpu.gpuReady() && gpu.x5Mes.state()==X5_COMPLETE);
        assert(packets==4 && probes==2 && adoptions==2 && vramReads && tableReads==264);
        auto &v=*gpu.fbAper;
        for(unsigned i=0;i<X5_GART_ENTRIES;i++)
            assert(read64(v,X5_GART_PT+8*i)==((gpu.fbPhys+4096ull*i)|0x71));
        assert(read64(regs,(0x1260+0x15a8)*4)==(gpu.fbPhys+X5_GART_SCRATCH)>>12);
        assert(read64(regs,(0x1260+0x15cb)*4)==(gpu.fbPhys+X5_GART_FAULT)>>12);
        for(unsigned i=0;i<960;i++)assert(v.at(0x2570000+4*i)==v.at(0x2576000+4*i));
    }
};
extern "C" { unsigned x5_lookup_case=0,x5_objects=0; }
static MesHost *activeHost=nullptr;
extern "C" uint64_t x5_test_clock(){
    assert(activeHost);
    auto &h=*activeHost;
    ++h.timeChecks;
    constexpr uint64_t base=1000;
    if(h.fault<84 || h.fault>=102)return base;
    unsigned target=(h.fault-84)%6;
    unsigned index=3*target+((h.fault-84)/6==1?2:3);
    if(h.timeChecks!=index)return base;
    return h.fault>=96?base-1:base+((target==3 || target==5)?500000000ull:2000000000ull);
}
extern "C" unsigned x5_mes_registry_phase(){
    assert(activeHost);
    return activeHost->gpu.gpuReady()?3:2;
}
extern "C" int64_t x5_mes_registry_value(const char *key,int64_t original){
    assert(activeHost);
    const auto &g=activeHost->gpu;
    const unsigned f=activeHost->fault;
    if(!strcmp(key,"phx-fb-mc-base"))return g.fbMcBase;
    if(!strcmp(key,"phx-fb-phys"))return g.fbPhys+(f==48?16*X5_MIB:0);
    if(!strcmp(key,"phx-fb-size"))return g.fbSize;
    if(!strcmp(key,"phx-fb-aper-len"))return g.fbAperLen;
    if(!strcmp(key,"phx-debug"))return f!=46;
    if(!strcmp(key,"phx-x5-wake-epoch"))return g.publishedEpoch+(f==47 || (f==49 && g.gpuReady()));
    if(!strcmp(key,"phx-x5-mes-state") && f==50 && g.gpuReady())return X5_INTERRUPTED;
    return original;
}
extern "C" int IOConnectCallScalarMethod(unsigned conn,unsigned sel,const uint64_t *in,unsigned n,
                                           uint64_t *out,unsigned *size){
    assert(activeHost && conn==1);
    return activeHost->scalar(sel,in,n,out,size);
}
extern "C" int IOConnectCallMethod(unsigned conn,unsigned sel,const uint64_t *in,unsigned n,
                                   const void *data,size_t length,uint64_t *,unsigned *,void *out,size_t *size){
    assert(activeHost && conn==1 && activeHost->gpu.x5Mes.held(&activeHost->reader));
    if(sel==X5_SEL_MES_DATA){
        assert(n==2 && in[0]==X5_MES_V1 && length>0 && length<=1024 && !out && !size);
        auto &h=*activeHost;
        auto upload=[&](const void *src,uint32_t bytes){
            IOExternalMethodArguments args{};
            args.scalarInput=in;args.scalarInputCount=n;
            args.structureInput=src;args.structureInputSize=bytes;
            return h.reader.route(sel,args);
        };
        if(!h.fault && in[1]>=0x2510000 && in[1]<0x2510800 && length==512){
            uint32_t payload[128]{};
            memcpy(payload,data,length);
            const unsigned before=h.gpu.x5Mes.schedule.stage;
            auto &v=*h.gpu.fbAper;
            for(unsigned b=0;b<4096;++b){
                auto &word=payload[b/32];
                word^=1u<<(b%32);
                assert(upload(payload,512)==kIOReturnBadArgument);
                word^=1u<<(b%32);
                assert(!h.gpu.gpuLock->held && h.gpu.x5Mes.schedule.stage==before);
                assert(v.at(in[1]+4*(b/32))==0);
                ++h.invalidFrames;
            }
        }
        if(!h.fault && (in[1]==0x2541010 || in[1]==0x2574010) && length==8){
            auto &v=*h.gpu.fbAper;
            const unsigned q=in[1]==0x2574010;
            const unsigned start=q?0x2570000+960*4:0x2540000;
            const unsigned pt=X5_GART_PT+8*(0x2520000>>12);
            const unsigned other[]={pt,pt+4,0x2520000+64*q,0x2511020,0x2511024,0x2511040,0x2511044};
            for(unsigned k=0;k<15;k++){
                auto &word=v.at(k<8?start+4*k:other[k-8]);
                for(unsigned bit=0;bit<32;bit++){
                    word^=1u<<bit;
                    assert(upload(data,8)==kIOReturnBadArgument);
                    word^=1u<<bit;
                    assert(!h.gpu.gpuLock->held && !read64(v,in[1]) && h.gpu.x5Mes.schedule.published==q);
                    ++h.invalidProbes;
                }
            }
            uint32_t words[2]{};
            memcpy(words,data,8);
            for(unsigned bit=0;bit<64;bit++){
                words[bit/32]^=1u<<(bit%32);
                assert(upload(words,8)==kIOReturnBadArgument && !read64(v,in[1]));
                words[bit/32]^=1u<<(bit%32);
                ++h.invalidProbes;
            }
        }
        if(!h.fault && in[1]==0x2511040 && length==16){
            auto &v=*h.gpu.fbAper;
            const auto before=h.gpu.x5Mes.schedule.stage;
            assert(before==5+3*h.packets);
            for(unsigned offset:{16,20,32,36,64,68}){
                auto &word=v.at(0x2511000+offset);
                for(unsigned b=0;b<32;b++){
                    const auto saved=word^(1u<<b);
                    word=saved;
                    assert(upload(data,16)==kIOReturnBadArgument && word==saved);
                    assert(!h.gpu.gpuLock->held && h.gpu.x5Mes.schedule.stage==before);
                    word^=1u<<b;
                    ++h.invalidClears;
                }
            }
        }
        if(!h.fault && in[1]==0x2511010 && length==8){
            auto &v=*h.gpu.fbAper;
            const unsigned before=h.gpu.x5Mes.schedule.stage;
            for(unsigned j=0;j<134;++j){
                unsigned controls[]={4,5,8,9,16,17};
                auto &word=v.at(j<128?0x2510000+h.packets*512+j*4:0x2511000+4*controls[j-128]);
                word^=1;
                assert(upload(data,8)==kIOReturnBadArgument);
                word^=1;
                assert(h.gpu.x5Mes.schedule.stage==before && read64(v,0x2511010)==128*h.packets);
                ++h.invalidFrames;
            }
        }
        auto r=upload(data,uint32_t(length));
        if(!h.fault && (in[1]==0x2541010 || in[1]==0x2574010)){
            assert(upload(data,8)==kIOReturnBadArgument);
            ++h.invalidProbes;
        }
        if(r)fprintf(stderr,"MES write rejected offset %llu size %u\\n",
                     (unsigned long long)in[1],unsigned(length));
        ++h.bursts;h.writes+=unsigned(length/4);
        return r;
    }
    assert((sel==2 && n==3) || (sel==102 && n==2));
    if(sel==102 && *size==1024){
        auto &h=*activeHost;
        assert(in[0]==X5_GART_PT+1024ull*h.tableReads++ && in[1]==256);
        assert(!h.registers && !h.packets);
        auto rc=h.readVram(in,n,out,size);
        if(h.fault==17 && h.tableReads==1)static_cast<uint32_t *>(out)[0]^=1;
        if(h.fault==18 && h.tableReads==256)static_cast<uint32_t *>(out)[255]^=128;
        if(h.fault==19 && h.tableReads==257)static_cast<uint32_t *>(out)[1]=1;
        if(h.fault==20 && h.tableReads==264)static_cast<uint32_t *>(out)[255]=1;
        if(h.fault==21 && h.tableReads==200)*size=0;
        if(h.fault==22 && h.tableReads==7)return 1;
        return rc;
    }
    assert(*size==in[1]*4 && *size<=16);
    if(sel==2){
        IOExternalMethodArguments a{};
        a.scalarInput=in;a.scalarInputCount=n;
        a.structureOutput=out;a.structureOutputSize=uint32_t(*size);
        if(auto rc=activeHost->reader.route(sel,a))return rc;
        *size=a.structureOutputSize;
        const unsigned f=activeHost->fault;
        if(f>=80 && f<=83 && activeHost->probes==1+f%2 && in[0]==0xc040u+f%2){
            auto sample=++activeHost->scratchSamples;
            if((f<82 && sample<=50) || (f>=82 && sample==2))*static_cast<uint32_t *>(out)=0;
        }
        if(f>=58 && f<64 && in[0]==x5_cp[f-58].dword)*static_cast<uint32_t *>(out)^=1;
        if((f==35 || f==36) && in[0]==0xc040u+(f-35))
            *static_cast<uint32_t *>(out)=0xdeadbeef;
        if(f>=23 && f<=32){
            constexpr unsigned pairs[]={0x1713,0x1733,0x16f3,0x15a8,0x15cb};
            if(in[0]==0x1260+pairs[(f-23)/2]+(f-23)%2)
                *static_cast<uint32_t *>(out)^=1;
        }
    }
    else return activeHost->readVram(in,n,out,size);
    return 0;
}
extern "C" int IOServiceClose(unsigned conn){
    assert(activeHost && conn==1);
    activeHost->gpu.x5Mes.release(&activeHost->reader);++activeHost->closed;
    return activeHost->fault==51?1:0;
}
static int startMes(MesHost &host){
    assert(!activeHost);
    activeHost=&host;
    char app[]="mesboot",mode[]="x5-start";
    char confirm[]="--acknowledge-device-writes",other[]="dump";
    char *args[]={app,mode,confirm,nullptr};
    char *bad[]={app,other,confirm,nullptr};
    assert(x5_mes_entry(1,args)==2 && x5_mes_entry(2,args)==2 && x5_mes_entry(3,bad)==2);
    assert(!host.closed && !host.writes);
    x5_lookup_case=host.fault;
    auto &gpu=host.gpu;
    const bool debug=gpu.debug;
    auto *mapping=gpu.mmio;
    gpu.debug=true;
    gpu.mmio=&host.regs;
    host.reader.hello=false;
    int result=x5_mes_entry(3,args);
    gpu.mmio=mapping;
    gpu.debug=debug;
    assert(!gpu.lifecycle.held && !gpu.gpu.held && !host.reader.mutex.held);
    assert(!x5_objects);
    activeHost=nullptr;
    return result;
}
