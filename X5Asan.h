#pragma once
// Test process only. On 64-bit Windows the first large allocation following
// the dynamic ASan mapping can have a shadow starting at the allocation base
// of HighShadow. Leave one allocation granule of *application* space empty.
// Never commit, remap or change permissions on any shadow page.
#if defined(_WIN64) && defined(__clang__)
#if __has_feature(address_sanitizer)
#define X5_TEST_WIN_ASAN 1
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#include <sanitizer/asan_interface.h>
#include <cstdio>
static bool x5_test_boundary(){
    size_t scale=0,offset=0;
    __asan_get_shadow_mapping(&scale,&offset);
    SYSTEM_INFO si{};
    GetSystemInfo(&si);
    const size_t granule=si.dwAllocationGranularity;
    if(scale!=3 || !offset || granule!=65536 || si.dwPageSize!=4096 ||
        uintptr_t(si.lpMaximumApplicationAddress)+granule+1!=(uintptr_t(1)<<47))return false;
    const uintptr_t first=offset+(uintptr_t(1)<<(47-scale));
    const uintptr_t shadow=offset+(first>>scale);
    MEMORY_BASIC_INFORMATION tail{},head{},app{};
    if(first%granule || shadow%si.dwPageSize ||
       !VirtualQuery((void*)(first-1),&tail,sizeof(tail)) ||
       !VirtualQuery((void*)shadow,&head,sizeof(head)) ||
       !VirtualQuery((void*)first,&app,sizeof(app)))return false;
    if(head.AllocationBase==nullptr || tail.AllocationBase!=head.AllocationBase ||
       uintptr_t(tail.BaseAddress)+tail.RegionSize!=first)return false;
    if(uintptr_t(head.AllocationBase)!=shadow){
        std::fputs("boundary=separate-reservation\n",stderr);
        return true;
    }
    if(app.State!=MEM_FREE){
        std::fputs("boundary=occupied\n",stderr);
        return false;
    }
    // Held until process exit, including static destructors.
    if(VirtualAlloc((void*)first,granule,MEM_RESERVE,PAGE_NOACCESS)!=(void*)first)return false;
    std::fputs("boundary=reserved\n",stderr);
    return true;
}
#endif
#endif
#ifndef X5_TEST_WIN_ASAN
static inline bool x5_test_boundary(){return true;}
#endif
