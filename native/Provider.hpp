// SPDX-License-Identifier: MIT
#pragma once
#include "X5Provider.h"
#include "X5Progress.h"
#include <CommonCrypto/CommonDigest.h>
#include <dlfcn.h>
#include <limits.h>
#include <mach-o/dyld.h>
#include <sys/stat.h>
#include <fcntl.h>
#include <unistd.h>
#include <cstdio>
#include <cstdlib>
#include <cstring>

namespace x5probe {
using Progress=int (*)(VkDevice,uint64_t *,uint32_t);
struct Provider {
    char file[PATH_MAX]{};
    void *lib{};
    bool digest() const {
        int fd=open(file,O_RDONLY|O_CLOEXEC|O_NOFOLLOW);
        if(fd<0)return false;
        struct stat st{};
        if(fstat(fd,&st) || !S_ISREG(st.st_mode) || st.st_size<=0 || st.st_size>128*1024*1024){
            close(fd);return false;
        }
        CC_SHA256_CTX ctx{};
        unsigned char value[CC_SHA256_DIGEST_LENGTH],buf[16384];
        CC_SHA256_Init(&ctx);
        off_t remaining=st.st_size;
        while(remaining>0){
            const auto got=read(fd,buf,sizeof buf);
            if(got<=0 || got>remaining){close(fd);return false;}
            CC_SHA256_Update(&ctx,buf,CC_LONG(got));
            remaining-=got;
        }
        const auto extra=read(fd,buf,1);
        close(fd);
        CC_SHA256_Final(value,&ctx);
        char hex[65]{};
        for(unsigned i=0;i<32;i++)snprintf(hex+2*i,3,"%02x",unsigned(value[i]));
        return extra==0 && !strcmp(hex,X5_DYLIB_SHA);
    }
    void *symbol(const char *key) const {
        if(!lib)return nullptr;
        void *entry=dlsym(lib,key);
        Dl_info info{};
        char path[PATH_MAX];
        if(!entry || !dladdr(entry,&info) || !info.dli_fname ||
           !realpath(info.dli_fname,path) || strcmp(path,file))return nullptr;
        return entry;
    }
    bool load(){
        char image[PATH_MAX],dir[PATH_MAX],resolved[PATH_MAX];
        uint32_t length=sizeof image;
        if(_NSGetExecutablePath(image,&length) || !realpath(image,dir))return false;
        char *slash=strrchr(dir,'/');
        if(!slash)return false;
        *slash=0;
        int n=snprintf(file,sizeof file,"%s/nvmtl/libvulkan_radeon.dylib",dir);
        if(n<=0 || size_t(n)>=sizeof file || !realpath(file,resolved) ||
           strcmp(file,resolved) || !digest())return false;
        lib=dlopen(file,RTLD_LOCAL|RTLD_NOW|RTLD_FIRST);
        auto contract=(uint64_t(*)(void))symbol("x5_radv_contract_v1");
        return contract && contract()==X5_RADV_COOKIE && digest();
    }
};
struct Session {
    Progress counters{},binding{};
    uint64_t pin[X5_BIND_LEN]{};
    bool load(const Provider &p){
        counters=(Progress)p.symbol("x5_radv_progress_v1");
        binding=(Progress)p.symbol("x5_radv_binding_v1");
        return counters && binding;
    }
    int operator()(VkDevice d,uint64_t *out,uint32_t size){
        uint64_t current[X5_BIND_LEN]{},data[X5_PROGRESS_LEN]{};
        if(!d || !out || size!=X5_PROGRESS_LEN || !binding || !counters ||
           binding(d,current,X5_BIND_LEN) || counters(d,data,X5_PROGRESS_LEN) ||
           !x5_sample(pin,current,data))return -1;
        memcpy(out,data,sizeof data);
        return 0;
    }
};
}
