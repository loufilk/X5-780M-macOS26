#pragma once
#include <stdint.h>
#include <stddef.h>
// Only used for the address-translator cache. The Vulkan provider owns pipeline storage.
#define X5_SHADER_ENTRY_LIMIT 4096u
#define X5_SHADER_BYTE_LIMIT (32u*1024u*1024u)
#define X5_SHADER_ITEM_LIMIT (2u*1024u*1024u)
static inline size_t x5_shader_cost(size_t input,size_t output){
    const size_t limit=X5_SHADER_ITEM_LIMIT, overhead=20;
    if(!input || !output || input>limit-overhead || output>limit-overhead-input)return 0;
    return input+output+overhead;
}
