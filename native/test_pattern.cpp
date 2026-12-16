#include "RingPattern.hpp"
#include <assert.h>
#include <stdio.h>
using namespace x5ring;
static uint64_t address(const uint32_t *p){ return p[0] | (uint64_t(p[1])<<32); }
int main(){
    unsigned changes = 0;
    for (unsigned kind=0; kind<4; ++kind) {
        Pattern p{mix(0x1574,kind),bool(kind&1)};
        const auto base = kind&1 ? highVA : lowVA;
        const uint64_t ticket = kind&2 ? 0x100000013ull : 5;
        Arena a;
        p.initialize(a);
        assert(p.write(a)==64 && ((a.w[0]>>16)&0x3fff)==62);
        assert((a.w[0]&0xff00)==0x3700 && a.w[1]==0x100500);
        assert(address(a.w+2)==base+4*input);
        assert(p.mismatch(a,false,ticket)==input);
        for (unsigned i=0; i<60; ++i) a.w[input+i]=a.w[4+i];
        for (unsigned phase=0; phase<2; ++phase) {
            if (phase) {
                assert(p.copy(a)==192);
                assert(p.mismatch(a,true,ticket)==output);
                for (unsigned i=0; i<32; ++i) {
                    const auto *packet=a.w+i*6;
                    assert(packet[0]==0xc0044000 && packet[1]==0x100502);
                    const auto src=address(packet+2),dst=address(packet+4);
                    assert(src==base+4*(input+31-i) && dst==base+4*(output+i));
                    a.w[(dst-base)/4]=a.w[(src-base)/4];
                }
            }
            const auto id=ticket+phase;
            a.w[fence]=uint32_t(id);
            a.w[fence+1]=uint32_t(id>>32);
            assert(p.mismatch(a,phase,id)==words);
            for (unsigned i=0; i<words; ++i) {
                a.w[i]^=0x40000000;
                assert(p.mismatch(a,phase,id)==i);
                a.w[i]^=0x40000000;
                ++changes;
            }
        }
    }
    printf("Fixed PM4 low/high addresses, WRITE_DATA and reverse COPY_DATA, %u mutations caught\n",changes);
}
