#pragma once
#include "RingPattern.hpp"
#include "PhxNativeABI.h"
#include "X5Progress.h"

namespace x5ring {
struct Request { phxn_cs_in header; phxn_cs_ib ib; };
static_assert(sizeof(Request)==sizeof(phxn_cs_in)+sizeof(phxn_cs_ib));
struct Trace {
    uint64_t epoch{}, first{}, last{};
    unsigned submits{}, waits{}, graphics{}, compute{}, passed{}, mismatch{words}, phase{};
};
template<class Port>
bool pair(Port &port, Arena &a, uint32_t ctx, uint32_t handle, Pattern pattern,
          bool firstGfx, Trace &trace) {
    if (!ctx || ctx>PHXN_MAX_CTX || !handle || !trace.epoch) return false;
    uint64_t before[X5_PROGRESS_LEN]{};
    trace.phase = 1;
    if (!port.progress(before) || !x5_progress_valid(before) ||
        before[X5_P_EPOCH]!=trace.epoch || before[X5_P_SUBMIT]!=before[X5_P_RETIRED] ||
        before[X5_P_SUBMIT]!=trace.last || before[X5_P_GFX]!=trace.graphics ||
        before[X5_P_COMPUTE]!=trace.compute) return false;
    pattern.initialize(a);
    for (unsigned phase=0; phase<2; ++phase) {
        const bool gfx = phase ? !firstGfx : firstGfx;
        const unsigned dw = phase ? pattern.copy(a) : pattern.write(a);
        a.w[fence]=a.w[fence+1]=UINT32_MAX;
        Request req{};
        req.header = {PHXN_ABI_VERSION,ctx,1,PHXN_CS_HAS_FENCE,handle,4*fence,0};
        req.ib.va_start = pattern.base();
        req.ib.ib_bytes = 4*dw;
        req.ib.ip_type = gfx ? PHX_AMDGPU_HW_IP_GFX : PHX_AMDGPU_HW_IP_COMPUTE;
        uint64_t ticket=0,done[3]{},after[X5_PROGRESS_LEN]{};
        trace.phase = 2+4*phase;
        __atomic_thread_fence(__ATOMIC_SEQ_CST);
        if (!port.submit(req,ticket) || ticket<=trace.last || ticket==PHXN_SEQ_LAST) return false;
        if (!trace.first) trace.first=ticket;
        ++trace.submits;
        ++trace.phase;
        if (!port.wait(ticket,done) || done[0] || done[1]!=ticket || done[2]!=ticket) return false;
        ++trace.waits;
        ++trace.phase;
        if (!port.progress(after) || !x5_progress_proves(before,after,gfx ? 2 : 1) ||
            after[X5_P_SUBMIT]!=ticket || after[X5_P_GFX]!=trace.graphics+unsigned(gfx) ||
            after[X5_P_COMPUTE]!=trace.compute+unsigned(!gfx)) return false;
        ++trace.phase;
        __atomic_thread_fence(__ATOMIC_SEQ_CST);
        trace.mismatch=pattern.mismatch(a,phase!=0,ticket);
        if (trace.mismatch!=words) return false;
        memcpy(before,after,sizeof(before));
        trace.last=ticket;
        if (gfx) ++trace.graphics; else ++trace.compute;
        ++trace.passed;
    }
    trace.phase=0;
    return true;
}
}
