#pragma once
#include <stdint.h>
namespace x5 {
// CRC checks are for staged data integrity. The source archive is independently SHA-256 pinned.
struct Payload { uint32_t kind,offset,size,crc; };
static constexpr Payload payloads[]={
    {32u,0x0u,2304u,0xd1dd978bu},
    {2u,0x0u,263168u,0xb9838b90u},
    {1u,0x100000u,263168u,0xa05230a6u},
    {4u,0x200000u,267008u,0x6633f115u},
    {71u,0x380000u,17408u,0xd61ca834u},
    {72u,0x3c0000u,16896u,0x5ed27ad8u},
    {33u,0x400000u,135648u,0x70db7c1fu},
    {34u,0x440000u,131072u,0x5d34d16fu},
    {81u,0x480000u,104272u,0xf9b23b32u},
    {82u,0x4c0000u,131072u,0x6c5e89ecu},
    {68u,0x500000u,66048u,0xe841f91cu},
    {69u,0x600000u,66048u,0x526c4c14u},
    {20u,0x700000u,2560u,0x7b22c386u},
    {21u,0x720000u,21104u,0x6c729927u},
    {26u,0x800000u,66048u,0xfb9960bbu},
    {48u,0x840000u,33280u,0x09325425u},
    {25u,0x880000u,8704u,0x3788fb99u},
    {8u,0x300000u,25088u,0x45e5a492u},
};
static_assert(sizeof(payloads)/sizeof(*payloads)==18);
}
