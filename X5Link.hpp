#pragma once
#include "X5Head.hpp"
namespace x5 {
// Planning only. No GPIO, AUX, voltage, PHY, PLL or modeset operations.
// Assumes RGB 8 bpc and DP 8b/10b without compression.
struct Transport {
    unsigned lanes,rateMbps,scdc;
    bool accepted;
};
inline Transport tmds(unsigned pixelKHz,unsigned sinkMaxKHz,bool scdc){
    if(!pixelKHz || pixelKHz>600000 || pixelKHz>sinkMaxKHz || (pixelKHz>340000 && !scdc))return {};
    return {3,0,pixelKHz>340000?3u:0u,true};
}
inline Transport displayPort(unsigned pixelKHz,unsigned maxLanes,unsigned maxRateMbps){
    if(!pixelKHz || (maxLanes!=1 && maxLanes!=2 && maxLanes!=4))return {};
    constexpr unsigned rates[]={1620,2700,5400,8100};
    for(unsigned rate:rates){
        if(rate>maxRateMbps)break;
        for(unsigned lanes=1;lanes<=maxLanes;lanes*=2){
            // Reserve three percent for transport overhead and clock tolerance.
            if(uint64_t(pixelKHz)*24*100<=uint64_t(lanes)*rate*800*97)return {lanes,rate,0,true};
        }
    }
    return {};
}
struct Train {
    enum State {Down,Clock,Equalize,Up,Failed};
    State phase=Down;
    unsigned tries=0;
    State next(bool plugged,bool allowed,bool clock,bool lanes,bool aligned){
        if(!plugged){tries=0;return phase=Down;}
        if(!allowed || phase==Failed)return phase=Failed;
        if(phase==Down){tries=0;return phase=Clock;}
        if(phase==Up)return phase=clock && lanes && aligned?Up:Failed;
        if(phase==Clock && clock){tries=0;return phase=Equalize;}
        if(phase==Equalize){
            if(!clock)return phase=Failed;
            if(lanes && aligned)return phase=Up;
        }
        if(++tries==5)return phase=Failed;
        return phase;
    }
};
}
