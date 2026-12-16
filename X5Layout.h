#pragma once
#include <stdint.h>

// X5HP4NAG private extension to the debug ABI. Both sides check the version.
#define X5_SEL_LAYOUT 114u
#define X5_SEL_BOOT 121u
#define X5_BOOT_V1 UINT64_C(0x583542540001)
#define X5_BOOT_WORDS 6u
enum X5BootRequest { X5_BOOT_QUERY, X5_BOOT_BEGIN, X5_BOOT_SEAL };
#define X5_LAYOUT_V1 0x583501u
#define X5_MIB (1ull<<20)
#define X5_TMR_OFF (128*X5_MIB)
#define X5_TMR_LEN (64*X5_MIB)
#define X5_TOC_OFF (64*X5_MIB)
#define X5_RING_OFF (17*X5_MIB)
typedef struct { uint64_t mc, phys, size, window; } X5Layout;

static inline int x5_gpu(uint16_t v,uint16_t d,uint8_t rev,uint16_t sv,uint16_t sd) {
    return v==0x1002 && d==0x1900 && rev==0xba && sv==0x1d05 && sd==0x5008;
}
static inline int x5_valid(X5Layout l) {
    const uint64_t limit=1ull<<48, min=X5_TMR_OFF+X5_TMR_LEN;
    return l.mc && l.phys && !((l.mc|l.phys|l.size|l.window)&((16*X5_MIB)-1)) &&
        l.size>=min && l.window>=min && l.size<=limit && l.window<=limit &&
        l.mc<=limit-l.size && l.phys<=limit-l.size;
}
static inline int x5_layout_regs(uint32_t base,uint32_t top,uint32_t phys,
                                 uint64_t len,X5Layout *out) {
    if (!out || base==UINT32_MAX || top==UINT32_MAX || phys==UINT32_MAX) return 0;
    base&=0xffffff; top&=0xffffff;
    if(top<base) return 0;
    const X5Layout l={(uint64_t)base<<24,(uint64_t)phys<<24,(uint64_t)(top-base+1)<<24,len};
    if(!x5_valid(l)) return 0;
    *out=l;
    return 1;
}
static inline int x5_same(X5Layout a,X5Layout b) {
    return x5_valid(a) && a.mc==b.mc && a.phys==b.phys && a.size==b.size && a.window==b.window;
}
static inline uint64_t x5_qword(const uint32_t *w) {
    return (uint64_t)w[0] | ((uint64_t)w[1]<<32);
}
static inline int x5_psp(X5Layout l,uint32_t cmd,const uint32_t *w,uint32_t n) {
    if(!x5_valid(l) || n!=6 || !w) return 0;
    if(cmd==5) return x5_qword(w)==l.mc+X5_TMR_OFF && w[2]==X5_TMR_LEN &&
        w[3]==2 && x5_qword(w+4)==l.phys+X5_TMR_OFF;
    return cmd==0x20 && x5_qword(w)==l.mc+X5_TOC_OFF && w[2]==0x900 &&
        !w[3] && !w[4] && !w[5];
}

static inline int x5_scanout(uint64_t w,uint64_t h,uint64_t pitch,uint64_t window) {
    // Require page-size multiples and keep the PSP ring and MES allocations out of the surface.
    return w==2560 && h==1600 && !(pitch&255) && pitch>=w*4 &&
        pitch<=(16*X5_MIB)/h && pitch<=window/h && !((pitch*h)&4095);
}

// Kernel pool helpers; the addresses are for validation only, never dereferenced here.
static inline int x5_span(uint64_t base,uint64_t size,uint64_t start,uint64_t length) {
    return base && size && length && base<=UINT64_MAX-size && start>=base &&
        length<=size && start-base<=size-length;
}
static inline int x5_pages(uint64_t requested,uint64_t cap,uint64_t *rounded) {
    if (!rounded || !requested || requested>cap || requested>UINT64_MAX-4095) return 0;
    const uint64_t result=(requested+4095)&~4095ull;
    if (result>cap) return 0;
    *rounded=result;
    return 1;
}

// mesboot sends 8 test dwords, optionally following the 960-dword graphics clear state.
static inline int x5_mes_proof(unsigned q,uint64_t submitted,uint32_t lo,uint32_t hi,uint32_t scratch,uint32_t writeback) {
    if(q>1 || (submitted!=8 && !(q==1 && submitted==968)))return 0;
    return lo==submitted && !hi && scratch==0xdeadbeefu &&
        writeback==(q?0x6f7a6f7au:0xfeedf00du);
}
// Only the two queue layouts constructed in this mesboot revision are eligible.
// Fence bit 0 is the queue selector. All addresses here are VRAM offsets.
static inline int x5_queue(const uint64_t *in) {
    if (!in || (in[4]!=8 && !(in[4]==968 && in[5]==0x2580001))) return 0;
    if(in[5]==0x2550000) return in[0]==0x2540000 && in[1]==1024 && in[2]==0x2541000 && in[3]==24;
    if(in[5]==0x2580001) return in[0]==0x2570000 && in[1]==2048 && in[2]==0x2574000 && in[3]==0x458;
    return 0;
}
