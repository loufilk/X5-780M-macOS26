// SPDX-License-Identifier: MIT
#pragma once
#include "X5Mes.h"
#include "X5Regions.h"
#define X5_REGISTRY_V1 0x58355201u
// Stable checkpoints only. In-flight, interrupted or stale combinations cannot admit another start.
enum X5Checkpoint { X5_HELD=0, X5_COLD=1, X5_FIRMWARE=2, X5_QUEUES=3 };
static inline unsigned x5_checkpoint(uint64_t startup,uint64_t boot,uint64_t mes,int online,int ready){
    if(!online)return X5_HELD;
    if(!startup && boot==X5_IDLE && mes==X5_IDLE && !ready)return X5_COLD;
    if(startup!=2 || boot!=X5_COMPLETE)return X5_HELD;
    if(mes==X5_IDLE && !ready)return X5_FIRMWARE;
    return mes==X5_COMPLETE && ready?X5_QUEUES:X5_HELD;
}
