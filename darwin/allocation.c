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
static struct n48n_ctx ctx_response;
static int call(void *opaque,uint32_t sel,const uint64_t *si,uint32_t ns,const void *in,size_t bytes,
                uint64_t *so,uint32_t *nout,void *out,size_t *os){
    if(sel==ACD_SEL_CTX){
        assert(in && bytes==sizeof(ctx_response) && *os==sizeof(ctx_response));
        memcpy(out,&ctx_response,sizeof(ctx_response));
        *os=length;
        return 0;
    }
    if(sel==ACD_SEL_HELLO) {
        assert(ns==2 && si[0]==1 && si[1]==N48N_HELLO_F_MINOR && !bytes);
    } else if(sel==ACD_SEL_BO_IMPORT_HOST) {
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
static unsigned mode, releases;
static int map(void *p,uint32_t h,void **out,size_t *n){
    assert(h==7);
    *out=mode==1?NULL:mode==4?(void *)(UINTPTR_MAX-4095):(void *)(uintptr_t)0x200000000ull;
    *n=mode==2?0:mode==3?8193:8192;
    return mode==5?ACD_KR_NOT_READY:0;
}
static int unmap(void *p,uint32_t h,void *address){
    assert(h==7 && address);
    releases++;
    return 0;
}
static void maps(struct acd_kext *k){
    size_t n=0;
    void *p=NULL;
    assert(!acd_kext_bo_map(k,7,&p,&n) && n==8192 && (uintptr_t)p==0x200000000ull);
    assert(!acd_kext_bo_unmap(k,7,p) && releases==1);
    for(mode=1;mode<=5;++mode){
        n=31;p=(void *)(uintptr_t)17;
        assert(acd_kext_bo_map(k,7,&p,&n)<0 && n==31 && (uintptr_t)p==17);
    }
    assert(releases==4);
    assert(acd_kext_bo_map(k,0,&p,&n)==-EINVAL);
    assert(acd_kext_bo_map(k,N48N_MAX_BOS,&p,&n)==-EINVAL);
    assert(acd_kext_bo_map(k,7,&p,NULL)==-EINVAL);
    puts("Five failed mapping outcomes preserve caller storage and balance accepted maps");
}
static void hello(struct acd_kext *k){
    const uint64_t good[4]={12u<<16|1u,34,64,8};
    struct acd_hello out;
    length=4;
    memcpy(reply,good,sizeof(good));
    assert(!acd_kext_hello(k,&out) && out.vmid==8 && out.minor==12);
    for(unsigned i=0;i<4;i++){
        for(unsigned j=32;j<=63;j+=31){
            memset(&out,0xa5,sizeof(out));
            struct acd_hello before;
            memcpy(&before,&out,sizeof(out));
            reply[i]|=1ull<<j;
            assert(acd_kext_hello(k,&out)==-EIO && !memcmp(&before,&out,sizeof(out)));
            reply[i]=good[i];
        }
    }
    reply[3]=16;
    assert(acd_kext_hello(k,&out)==-EIO);
    reply[3]=8;reply[2]=0;
    assert(acd_kext_hello(k,&out)==-EIO);
    puts("Hello refused 8 narrowing collisions, an invalid VMID and an empty IB limit");
}
static void contexts(struct acd_kext *k){
    struct n48n_ctx in={.op=AMDGPU_CTX_OP_ALLOC_CTX},out;
    length=sizeof(out);
    for(unsigned i=0;i<=N48N_MAX_CTX+1;i++){
        ctx_response.op=i;
        out.op=123;
        int rc=acd_kext_ctx(k,&in,&out);
        if(i && i<=N48N_MAX_CTX) assert(!rc && out.op==i);
        else assert(rc==-EIO && out.op==123);
    }
    ctx_response.op=5;
    for(unsigned i=0;i<3;i++){
        ctx_response.flags=(i==0);
        ctx_response.ctx_id=(i==1);
        ctx_response.priority=(i==2);
        assert(acd_kext_ctx(k,&in,&out)==-EIO && out.op==123);
    }
    ctx_response=(struct n48n_ctx){.op=5};
    for(length=0;length<sizeof(out);++length)
        assert(acd_kext_ctx(k,&in,&out)==-EIO && out.op==123);
    length=sizeof(out);in.op=AMDGPU_CTX_OP_QUERY_STATE2;
    ctx_response.flags=1;
    assert(!acd_kext_ctx(k,&in,&out) && out.flags==1);
    puts("64 context IDs accepted, 21 malformed replies blocked, state query preserved");
}
int main(void){
    const struct acd_kext_ops ops={.call=call,.map=map,.unmap=unmap};
    struct acd_kext *k=acd_kext_create(&ops,NULL);
    assert(k);
    allocations(k);
    imports(k);
    maps(k);
    hello(k);
    contexts(k);
    acd_kext_destroy(k);
}
