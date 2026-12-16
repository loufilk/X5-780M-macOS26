#pragma once
#include "ImageSet.hpp"
#include "PhxNativeABI.h"
#include "X5Mes.h"

namespace x5client {
// The transport receives only the fixed operation shapes in this client.
// Never auto-retry a call after losing the reply, even on an interrupt.
struct Receipt {
    uint64_t epoch{};
    unsigned calls{}, chunks{}, bytes{}, loads{}, last{}, failed{};
    uint32_t driver{}, pmfw{}, transport{};
    unsigned command{}, payload{};
    const char *operation{"inputs"};
    bool acknowledged{}, malformed{};
};

template<class Transport> class BootClient {
    Transport &io;
    Receipt &r;
    uint64_t reply[X5_BOOT_WORDS]{};
    bool invoke(uint32_t op, const uint64_t *in, uint32_t n, uint32_t want,
                const uint8_t *bytes = nullptr, uint32_t count = 0) {
        memset(reply, 0, sizeof(reply));
        uint32_t got = want;
        r.last = op;
        r.command = 0;
        r.payload = 0;
        switch(op) {
        case PHXN_SEL_HELLO: r.operation="hello"; break;
        case X5_SEL_LAYOUT: r.operation="layout"; break;
        case X5_SEL_BOOT: r.operation=in[1]==X5_BOOT_BEGIN?"begin":in[1]==X5_BOOT_SEAL?"seal":"query"; break;
        case PHXN_SEL_DBG_PSP_RING: r.operation="ring"; break;
        case PHXN_SEL_DBG_FW_STAGE:
            r.operation="stage"; r.payload=r.chunks ? r.loads+2 : 1; break;
        case PHXN_SEL_DBG_PSP_RAW:
            r.command=in[0]==0x20 ? 1 : 2;
            r.operation=r.command==1 ? "load-toc":"setup-tmr"; break;
        case PHXN_SEL_DBG_PSP_LOADIPFW:
            r.command=r.loads+3; r.payload=r.loads+2; r.operation="load-ip"; break;
        case PHXN_SEL_DBG_PSP_CTL: r.command=20; r.operation="autoload"; break;
        case PHXN_SEL_DBG_SMU:
            r.operation=in[0]==3?"smu-interface":in[0]==2?"smu-version":"enable-imu"; break;
        default: return false;
        }
        r.failed = ++r.calls;
        r.transport = io.call(op, in, n, bytes, count, reply, got);
        r.malformed = !r.transport && got != want;
        return !r.transport && !r.malformed;
    }
    bool session(unsigned op, unsigned state) {
        const uint64_t in[] = {X5_BOOT_V1, op, r.epoch};
        if (!invoke(X5_SEL_BOOT, in, 3, X5_BOOT_WORDS) || reply[0] != X5_BOOT_V1 ||
            !reply[1] || (r.epoch && reply[1] != r.epoch) || reply[2] != state ||
            reply[3] != (op == X5_BOOT_BEGIN) || reply[4] != (op == X5_BOOT_SEAL ? 3u : 0u) ||
            reply[5] != (op == X5_BOOT_SEAL)) return false;
        r.epoch = reply[1];
        return true;
    }
    bool result(){
        return !reply[0] && reply[1] <= UINT32_MAX &&
                reply[2] <= UINT32_MAX && reply[3] <= UINT32_MAX;
    }
    bool readLayout(X5Layout &l) {
        const uint64_t ver = X5_LAYOUT_V1;
        if (!invoke(X5_SEL_LAYOUT, &ver, 1, 4)) return false;
        l = {reply[0], reply[1], reply[2], reply[3]};
        return x5_valid(l);
    }
    bool stage(const ImageSet &set, unsigned i) {
        const auto &p = x5::payloads[i];
        const auto *data = set.data(i);
        if (!data) return false;
        for (uint32_t pos = 0; pos < p.size;) {
            const uint64_t off = p.offset + pos;
            uint32_t size = p.size - pos;
            if (size > 4096) size = 4096;
            if (!invoke(PHXN_SEL_DBG_FW_STAGE, &off, 1, 0, data+pos, size)) return false;
            ++r.chunks;
            r.bytes += size;
            pos += size;
        }
        return true;
    }
    bool smu(unsigned command, unsigned value, uint32_t *version) {
        const uint64_t in[] = {command, value};
        if (!invoke(PHXN_SEL_DBG_SMU, in, 2, 2) || reply[0] != 1 ||
            reply[1] > UINT32_MAX) return false;
        if (version) {
            if (!reply[1] || reply[1] == UINT32_MAX) return false;
            *version = uint32_t(reply[1]);
        }
        return true;
    }
public:
    BootClient(Transport &transport, Receipt &receipt): io(transport), r(receipt) {}
    bool probe(X5Layout &layout) {
        const uint64_t hello[] = {PHXN_ABI_VERSION, PHXN_HELLO_F_MINOR};
        return invoke(PHXN_SEL_HELLO, hello, 2, 4) &&
            reply[0] == (PHXN_ABI_VERSION | (PHXN_ABI_MINOR << 16)) &&
            reply[1] == 34 && reply[2] == PHXN_MAX_IBS && reply[3] == PHXN_VMID &&
            readLayout(layout);
    }
    bool start(const ImageSet &set, uint64_t expectedEpoch = 0) {
        if (r.calls || !set.data(17)) return false;
        X5Layout l{}, verified{};
        r.epoch = expectedEpoch;
        if (!probe(l) || !session(X5_BOOT_QUERY, X5_IDLE) ||
            !session(X5_BOOT_BEGIN, X5_RESERVED)) return false;
        const uint64_t ring[] = {1, X5_RING_OFF};
        if (!invoke(PHXN_SEL_DBG_PSP_RING, ring, 2, 4) ||
            reply[0] > UINT32_MAX || (reply[0] & 0x8000ffff) != 0x80000000 ||
            reply[1] != l.mc + X5_RING_OFF || reply[2] > 1 || reply[3]) return false;
        if (!stage(set, 0)) return false;
        const uint64_t toc = l.mc + X5_TOC_OFF;
        const uint64_t raw[] = {0x20, uint32_t(toc), toc>>32, x5::payloads[0].size, 0, 0, 0};
        if (!invoke(PHXN_SEL_DBG_PSP_RAW, raw, 7, 4) || !result()) return false;
        if (!readLayout(verified) || !x5_same(l, verified)) return false;
        const uint64_t mc = l.mc + X5_TMR_OFF, phys = l.phys + X5_TMR_OFF;
        const uint64_t reserve[] = {5, uint32_t(mc), mc>>32, X5_TMR_LEN, 2, uint32_t(phys), phys>>32};
        if (!invoke(PHXN_SEL_DBG_PSP_RAW, reserve, 7, 4) || !result()) return false;
        for (unsigned i = 1; i < 18; ++i) {
            if (!stage(set, i)) return false;
            const auto &p = x5::payloads[i];
            const uint64_t load[] = {p.kind, p.offset, p.size};
            if (!invoke(PHXN_SEL_DBG_PSP_LOADIPFW, load, 3, 4) || !result()) return false;
            ++r.loads;
        }
        const uint64_t autoload[] = {2, 0};
        if (!invoke(PHXN_SEL_DBG_PSP_CTL, autoload, 2, 4) || !result()) return false;
        if (!smu(3, 0, &r.driver) || !smu(2, 0, &r.pmfw) || !smu(0x16, 1, nullptr))
            return false;
        if (!readLayout(verified) || !x5_same(l, verified)) return false;
        if (!session(X5_BOOT_SEAL, X5_COMPLETE)) return false;
        r.failed = 0;
        r.acknowledged = true;
        return true;
    }
};
}
