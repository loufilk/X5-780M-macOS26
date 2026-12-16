// SPDX-License-Identifier: MIT
#include <assert.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <vulkan/vulkan.h>
typedef uint32_t mach_port_t;
#include "nvmtl_vk.h"
static void nvlog(const char *fmt,...){(void)fmt;}
#include "Slots.inc"
static void slots(void){
    nvk_cmdbuf c={0};
    assert(!nvmtl_bind_slot(&c,0,0,NVMTL_SLOT_NONE,NULL,0));
    nvmtl_bindtable *t=c.table;
    assert(t && X5_SLOT_WORDS==6 && NVMTL_NBIND==321);
    for(unsigned set=0;set<2;set++)
    for(unsigned i=0;i<NVMTL_NBIND;i++){
        memset(t,0,sizeof *t);
        uint8_t kind=i<NVMTL_NBUF?NVMTL_SLOT_BUF:NVMTL_SLOT_TEX;
        assert(!nvmtl_bind_slot(&c,set,i,kind,t,0));
        assert(t->dirty[set] && !t->dirty[1-set] && t->texgen[set]==1 && !t->texgen[1-set]);
        for(unsigned k=0;k<X5_SLOT_WORDS;k++){
            assert(t->chg[set][k]==(i/64==k?UINT64_C(1)<<(i%64):0));
            assert(!t->chg[1-set][k]);
        }
        t->dirty[set]=0;
        assert(!nvmtl_bind_slot(&c,set,i,kind,t,0) && !t->dirty[set]);
        assert(t->texgen[set]==1);
        t->s[set][i].size=17;
        assert(nvmtl_vk_bind_buffer_offset(&c,set,i,16)==(i<NVMTL_NBUF?0:-1));
        assert(t->dirty[set]==(i<NVMTL_NBUF));
        assert(nvmtl_vk_bind_buffer_offset(&c,set,i,17)==-1);
    }
    assert(nvmtl_bind_slot(&c,2,0,0,0,0) && nvmtl_bind_slot(&c,1,NVMTL_NBIND,0,0,0));
    assert(nvmtl_bind_slot(0,0,0,0,0,0));
    free(t);
    puts("642 isolated binding slots, both sets and all 128 storage textures");
}
#include "descriptor_cases.h"
int main(void){
    texture_cases();
    pool_cases();
    slots();
    return 0;
}
