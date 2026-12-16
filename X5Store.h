// SPDX-License-Identifier: MIT
// Publish expendable cache entries using a sibling file. No cross-directory
// replacement service, permission changes or retry in a different location.
#pragma once
#include <errno.h>
#include <stddef.h>
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

typedef struct {
    int (*create)(char *);
    ptrdiff_t (*append)(int,const void *,size_t);
    int (*finish)(int);
    int (*publish)(const char *,const char *);
    int (*discard)(const char *);
} X5StoreIO;

static inline int x5_store_entry(const X5StoreIO *io,const char *path,const void *bytes,size_t size){
    if(!io || !path || !*path || !bytes || !size)return 0;
    const char suffix[]=".x5-XXXXXX";
    size_t n=strlen(path);
    if(path[n-1]=='/' || n>SIZE_MAX-sizeof suffix)return 0;
    char *temp=(char *)malloc(n+sizeof suffix);
    if(!temp)return 0;
    memcpy(temp,path,n);
    memcpy(temp+n,suffix,sizeof suffix);
    const int fd=io->create(temp);
    int ok=fd>=0;
    if(ok){
        const uint8_t *p=(const uint8_t *)bytes;
        unsigned interrupted=0;
        while(size){
            const size_t chunk=size>1048576?1048576:size;
            const ptrdiff_t wrote=io->append(fd,p,chunk);
            if(wrote<0 && errno==EINTR && interrupted++<16)continue;
            if(wrote<=0 || (size_t)wrote>chunk){ok=0;break;}
            interrupted=0;
            size-=(size_t)wrote;
            p+=wrote;
        }
        if(io->finish(fd))ok=0;
        if(ok && io->publish(temp,path))ok=0;
        if(!ok)io->discard(temp);
    }
    free(temp);
    return ok;
}

#ifdef __APPLE__
#include <fcntl.h>
#include <stdio.h>
#include <unistd.h>
static inline int x5_store_create(char *path){return mkostemp(path,O_CLOEXEC);}
static inline ptrdiff_t x5_store_append(int fd,const void *p,size_t n){return write(fd,p,n);}
static inline int x5_store_file(const char *path,const void *bytes,size_t size){
    static const X5StoreIO io={x5_store_create,x5_store_append,close,rename,unlink};
    return x5_store_entry(&io,path,bytes,size);
}
#endif
