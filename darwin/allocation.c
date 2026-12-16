// SPDX-License-Identifier: MIT
// Synthetic IOKit replies. No device open or page mapping.
#include "ac_darwin_kext.h"
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
int acd_mock_open(struct acd_kext **p){(void)p;return -ENODEV;}
int acd_kext_open_iokit(struct acd_kext **p){(void)p;return -ENODEV;}
static uint64_t reply[4];
static unsigned length=4;
static int call(void *opaque,uint32_t sel,const uint64_t *si,uint32_t ns,const void *in,size_t bytes,
                uint64_t *so,uint32_t *nout,void *out,size_t *os){
    if(sel==ACD_SEL_BO_IMPORT_HOST) {
        assert(ns==4 && si[0]==0x100000000ull && si[1]==8192 && !si[2] && !si[3]);
        assert(!bytes && !in);
    } else assert(sel==ACD_SEL_BO_CREATE && in && bytes==sizeof(struct n48n_gem_create_in));
    assert(*nout==4);
    memcpy(so,reply,sizeof(reply));*nout=length;
    return 0;
}
static void allocations(struct acd_kext *k){
    struct n48n_gem_create_in in={4097,4096,2,0};
    struct acd_bo_created out;
    unsigned rejected=0;
    const uint64_t good[4]={1,8192,2,N48N_PLACED_ZEROED};
    memcpy(reply,good,sizeof(good));
    assert(!acd_kext_bo_create(k,&in,&out));
    assert(out.handle==1 && out.size==8192 && out.domain==2 && out.bits==2);
    for(unsigned i=0;i<4;i++){
        const uint64_t invalid[4][5]={{0,N48N_MAX_BOS,UINT32_MAX,UINT64_MAX,1ull<<32},
            {0,4096,4097,12288,UINT64_MAX},{0,1,4,6,0x100000002ull},{0,4,8,0x100000002ull,UINT64_MAX}};
        for(unsigned j=0;j<5;j++){
            memcpy(reply,good,sizeof(good));
            reply[i]=invalid[i][j];
            assert(acd_kext_bo_create(k,&in,&out)==-EIO);
            assert(out.handle==1 && out.size==8192 && out.domain==2 && out.bits==2);
            rejected++;
        }
    }
    memcpy(reply,good,sizeof(good));
    for(length=0;length<4;length++)assert(acd_kext_bo_create(k,&in,&out)==-EIO);
    in.domains=6;reply[2]=4;
    reply[3]=N48N_PLACED_CPU_MAPPABLE|N48N_PLACED_ZEROED;
    assert(!acd_kext_bo_create(k,&in,&out));
    reply[3]=N48N_PLACED_HI_POOL;
    assert(!acd_kext_bo_create(k,&in,&out));
    in.bo_size=0;
    assert(acd_kext_bo_create(k,&in,&out)==-EINVAL);
    in.bo_size=UINT64_MAX;
    assert(acd_kext_bo_create(k,&in,&out)==-EINVAL);
    printf("%u malformed allocation fields, 4 truncated responses and 2 invalid sizes rejected\n",rejected);
}
static void imports(struct acd_kext *k){
    struct acd_bo_imported out={0};
    void *host=(void *)(uintptr_t)0x100000000ull;
    const uint64_t expected[]={1,8192,0,0};
    memcpy(reply,expected,sizeof(reply));
    assert(!acd_kext_bo_import_host(k,host,8192,&out));
    reply[3]=N48N_PLACED_HOST_IMPORT;
    assert(!acd_kext_bo_import_host(k,host,8192,&out));
    assert(out.handle==1 && out.size==8192 && out.bits==N48N_PLACED_HOST_IMPORT);
    for(unsigned i=0;i<4;++i){
        memcpy(reply,expected,sizeof(reply));
        reply[i]|=1ull<<40;
        assert(acd_kext_bo_import_host(k,host,8192,&out)==-EIO);
        assert(out.handle==1 && out.size==8192 && !out.gpu_va && out.bits==N48N_PLACED_HOST_IMPORT);
    }
    assert(acd_kext_bo_import_host(k,NULL,8192,&out)==-EINVAL);
    assert(acd_kext_bo_import_host(k,host,0,&out)==-EINVAL);
    assert(acd_kext_bo_import_host(k,(char *)host+1,8192,&out)==-EINVAL);
    assert(acd_kext_bo_import_host(k,host,8193,&out)==-EINVAL);
    assert(acd_kext_bo_import_host(k,(void *)(UINTPTR_MAX-4095),8192,&out)==-EINVAL);
    puts("Validated pinned and generic host import responses, rejected nine inconsistencies");
}
int main(void){
    const struct acd_kext_ops ops={.call=call};
    struct acd_kext *k=acd_kext_create(&ops,NULL);
    assert(k);
    allocations(k);
    imports(k);
    acd_kext_destroy(k);
}
