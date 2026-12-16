// SPDX-License-Identifier: MIT
#define main x5_independent_suite
#include "replay.cpp"
#undef main
#include "mes_host.hpp"
int main(){
    Memory aperture;
    Inputs input;
    readInputs(input);
    PhxBringup g(aperture);
    assert(boot(g,input,false)==kIOReturnSuccess);
    MesHost test(g);
    assert(startMes(test)==0);
    test.verify();
    submission(g);
    printf("MES verified %u scalar writes, 32768 PTEs, 4 packets, 2 queues\n",test.writes);
}
