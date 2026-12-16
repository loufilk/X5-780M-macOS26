#include "X5Boot.hpp"
#include <cassert>
#include <cstdio>
#include <vector>
#ifdef _WIN32
#include <io.h>
#include <fcntl.h>
#endif
using S=x5::Startup::Step;
int main(){
#ifdef _WIN32
    assert(_setmode(_fileno(stdin),_O_BINARY)!=-1);
#endif
    std::vector<uint8_t> payload[18];
    for(unsigned i=0;i<18;i++){
        auto &p=payload[i];
        p.resize(x5::payloads[i].size);
        assert(fread(p.data(),1,p.size(),stdin)==p.size());
    }
    assert(fgetc(stdin)==EOF);
    unsigned rejects=0,good=0;
    for(unsigned test=0;test<64;test++){
        x5::Startup state;
        for(unsigned k=0;k<21;k++){
            S op=state.step();
            assert(!state.ready());
            assert(op==(k==0?S::Toc:k==1?S::Reserve:k<19?S::Load:k==19?S::Autoload:S::Enable));
            if(auto p=state.pending()){
                unsigned i=unsigned(p-x5::payloads);
                auto bytes=payload[i];
                if(test==42+i)bytes.back()^=1;
                uint32_t at=0;
                const unsigned chunk=(test<61?4096:test==61?1024:test==62?508:4);
                while(at<bytes.size()){
                    uint32_t count=p->size-at;
                    if(count>chunk)count=chunk;
                    assert(!state.permits(op,p->kind,p->offset,p->size));
                    if(!state.stage(p->offset+at,&bytes[at],count))break;
                    at+=count;
                }
                if(test==42+i){assert(state.step()==S::Failed);break;}
                assert(state.permits(op,p->kind,p->offset,p->size));
                assert(!state.permits(op,p->kind^1,p->offset,p->size));
                assert(!state.permits(op,p->kind,p->offset+4,p->size));
                assert(!state.permits(op,p->kind,p->offset,p->size-4));
            }else assert(state.permits(op));
            uint64_t value=test==k?UINT32_MAX:(op==S::Enable?1:0);
            if(!state.complete(op,test!=21+k,value))break;
        }
        assert(state.ready()==(test>=60));
        if(state.ready()){assert(state.step()==S::Ready);good++;}
        else {assert(state.step()==S::Failed);rejects++;}
        state.reset();
        assert(!state.ready() && state.step()==S::Toc);
    }
    assert(rejects==60 && good==4);
    printf("Phoenix startup: %u valid chunkings, %u failures blocked, no I/O to hardware\n",good,rejects);
}
