// SPDX-License-Identifier: MIT
#include "ac_darwin_kext.h"
#include <assert.h>
#include <stdio.h>
#include "session.inc"
int main(void){
   struct acd_hello h={.abi=1,.minor=12,.build=34,.vmid=8,.max_ibs=64};
   struct n48n_info info={.abi_version=1,.kext_build=34,.vmid=8,.gb_addr_config=0x242,
       .gc_version=0xb0001,.max_ibs=64,.max_bos=4096,.fence_slots=16,.reserved={[2]=12}};
   struct phx_topology p={.version=1,.flags=3,.vendor=0x1002,.device=0x1900,.revision=0xba,
       .subvendor=0x1d05,.subdevice=0x5008,.num_shader_engines=1,.num_shader_arrays_per_engine=2,
       .num_cu_per_sh=6,.num_rb_pipes=4,.enabled_rb_pipes_mask=15,.cu_active_number=12,.cu_bitmap={{63,63}}};
   assert(x5_session(&h,&info,&p));
   unsigned refused=0;
#define FLIP(field) do{field^=1;assert(!x5_session(&h,&info,&p));field^=1;refused++;}while(0)
   FLIP(h.vmid);FLIP(h.abi);FLIP(h.build);FLIP(h.max_ibs);FLIP(h.minor);
   FLIP(info.gc_version);FLIP(info.gb_addr_config);FLIP(info.vram_vis_free);FLIP(info.vram_hi_free);
   FLIP(info.max_bos);FLIP(info.fence_slots);FLIP(info.gtt_used);FLIP(info.reserved[2]);
   FLIP(p.version);FLIP(p.device);FLIP(p.vendor);FLIP(p.revision);FLIP(p.subdevice);FLIP(p.subvendor);
   FLIP(p.cu_bitmap[0][0]);FLIP(p.cu_bitmap[0][1]);FLIP(p.num_rb_pipes);FLIP(p.reserved[0]);
   p.flags=PHX_TOPOLOGY_CAPTURED;assert(!x5_session(&h,&info,&p));refused++;
   printf("session mismatches rejected %u\n",refused);
}
