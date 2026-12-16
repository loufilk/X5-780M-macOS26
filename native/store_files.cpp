// SPDX-License-Identifier: MIT
// Run only in a new temporary directory. Windows substitutes the OS file calls.
#include "X5Store.h"
#include <array>
#include <atomic>
#include <cassert>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <thread>
#include <vector>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#include <sys/stat.h>
#include <windows.h>
static int createFile(char *path){
    static std::atomic<unsigned> index;
    std::snprintf(path+strlen(path)-6,7,"%06u",index.fetch_add(1));
    return _open(path,_O_WRONLY|_O_CREAT|_O_EXCL|_O_NOINHERIT|_O_BINARY,_S_IREAD|_S_IWRITE);
}
static ptrdiff_t appendFile(int fd,const void *bytes,size_t count){
    return _write(fd,bytes,unsigned(count));
}
static int publishFile(const char *from,const char *to){
    return MoveFileExA(from,to,MOVEFILE_REPLACE_EXISTING)?0:-1;
}
static int storeFile(const char *path,const void *bytes,size_t size){
    static const X5StoreIO io={createFile,appendFile,_close,publishFile,_unlink};
    return x5_store_entry(&io,path,bytes,size);
}
#elif defined(__APPLE__)
#define storeFile x5_store_file
#else
#include <unistd.h>
static int storeFile(const char *path,const void *bytes,size_t size){
    static const X5StoreIO io={mkstemp,write,close,rename,unlink};
    return x5_store_entry(&io,path,bytes,size);
}
#endif

int main(){
    namespace fs=std::filesystem;
    assert(fs::create_directory("store-test"));
    const char *path="store-test/key";
    std::atomic<unsigned> successes{0};
    std::vector<std::thread> threads;
    for(unsigned i=1;i<=8;i++)
        threads.emplace_back([&,i]{
            std::array<unsigned char,8193> body{};
            for(unsigned round=0;round<32;round++){
                body.fill(static_cast<unsigned char>(i+round*8));
                successes+=storeFile(path,body.data(),body.size());
            }
        });
    for(auto &t:threads)t.join();
    assert(successes>0 && fs::file_size(path)==8193);
    std::ifstream file(path,std::ios::binary);
    const int first=file.get();
    assert(first!=EOF);
    for(unsigned i=1;i<8193;i++)assert(file.get()==first);
    assert(file.get()==EOF);
    file.close();
    for(const auto &item:fs::directory_iterator("store-test"))assert(fs::equivalent(item.path(),path));
    assert(!storeFile("store-test/missing/file","a",1));
    printf("256 competing cache writes, %u published, intact final file and no leftovers\n",successes.load());
}
