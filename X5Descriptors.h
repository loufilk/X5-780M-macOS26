// SPDX-License-Identifier: PolyForm-Noncommercial-1.0.0
// Adapted from NullMoth bmask and luuumi-dev/nullarc #37 (7cfbb30d).
#pragma once
#include <stdint.h>
#include <stdlib.h>
#include <string.h>

// Collect descriptor sets before consuming Binding decorations. SPIR-V permits
// either order. Unknown group decorations fall back to the full binding set.
static inline int x5_descriptor_mask(const void *data, size_t bytes, uint64_t out[4],
                                     int splitFetch, uint32_t addressBit,
                                     uint32_t addressBinding, uint32_t storageBase,
                                     uint32_t storageCount) {
    if (!out) return 0;
    memset(out,0,4*sizeof(uint64_t));
    if (!data || (uintptr_t)data%4 || bytes%4 || bytes<20 || addressBit>=256) return 0;
    const uint32_t *words=(const uint32_t *)data;
    const size_t n=bytes/4;
    const uint32_t bound=words[3];
    if (words[0]!=0x07230203u || !bound || bound>=(1u<<24)) return 0;
    uint8_t *sets=(uint8_t *)calloc(bound,1);
    if (!sets) return 0;
    uint64_t bits[4]={0,0,0,0};
    int ok=1;
    for (int pass=0;pass<2 && ok;pass++) {
        for (size_t i=5;i<n;) {
            const uint32_t wc=words[i]>>16, op=words[i]&65535u;
            if (!wc || wc>n-i || (op>=73 && op<=75) || (op==71 && wc<3)) { ok=0; break; }
            if (op==71 && (words[i+2]==33 || words[i+2]==34)) {
                const uint32_t id=words[i+1];
                if (wc!=4 || !id || id>=bound) { ok=0; break; }
                const uint32_t v=words[i+3];
                if (!pass && words[i+2]==34) {
                    if (v>3 || (sets[id] && sets[id]!=v+1)) { ok=0; break; }
                    sets[id]=(uint8_t)(v+1);
                }
                if (pass && words[i+2]==33 && sets[id]!=3 && !(splitFetch && sets[id]==4)) {
                    const uint32_t bit=v==addressBinding ? addressBit : v;
                    if (v==addressBinding || v<addressBit) bits[bit/64]|=UINT64_C(1)<<(bit%64);
                    else if (v<storageBase || v-storageBase>=storageCount) { ok=0; break; }
                }
            }
            i+=wc;
        }
    }
    free(sets);
    if (ok) memcpy(out,bits,sizeof(bits));
    return ok;
}
