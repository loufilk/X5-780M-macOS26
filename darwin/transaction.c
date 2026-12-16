// SPDX-License-Identifier: MIT
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include <string.h>
#include "ac_darwin_drm.h"
#include "ac_darwin_kext.h"
#include "util/u_sync_provider.h"
int acd_mock_open(struct acd_kext **k) { (void)k; return -ENODEV; }
int acd_kext_open_iokit(struct acd_kext **k) { (void)k; return -ENODEV; }

struct acd_core { struct acd_kext *kext; };
struct acd_device { struct acd_core *core; struct util_sync_provider *sync; };
#define ACD_CS_DEP_TIMEOUT_NS 1000000000ull
#include "transaction.inc"

struct race {
   struct util_sync_provider *p;
   uint32_t victim;
   unsigned mode, submits, waits;
   uint64_t now;
};
static uint64_t now_ns(void *ctx)
{
   return ((struct race *)ctx)->now;
}
static void replace(struct race *a)
{
   uint32_t h;
   assert(!a->p->destroy(a->p, a->victim));
   assert(!a->p->create(a->p, 0, &h) && h == a->victim);
}
static int post(void *ctx, uint32_t sel, const uint64_t *si, uint32_t n, const void *in, size_t bytes,
                uint64_t *so, uint32_t *no, void *out, size_t *os)
{
   struct race *a = ctx;
   assert(sel == ACD_SEL_SUBMIT && !n && *no == 1 && bytes == sizeof(struct n48n_cs_in) + sizeof(struct n48n_cs_ib));
   if (a->mode == 2)
      replace(a);
   ++a->submits;
   *so = 39;
   return 0;
}
static int poll_seq(void *ctx, uint64_t seq, uint64_t ns, bool *busy, uint64_t *done)
{
   struct race *a = ctx;
   assert(seq == 37 + a->waits && ns > 0);
   if (a->mode == 3) a->now += 499999999;
   if (a->mode == 4) a->now += 500000000;
   if (a->mode == 5) a->now += 1000000001;
   if (a->mode == 6) --a->now;
   ++a->waits;
   if (a->mode == 1)
      replace(a);
   *busy = false;
   *done = seq;
   return 0;
}

int main(void)
{
   for (unsigned mode = 0; mode < 7; ++mode) {
      for (unsigned engine = 0; engine < 2; engine++) {
         struct race a = {.mode = mode, .now = 256};
         const struct acd_sync_backend be = {.wait_seq = poll_seq, .ctx = &a};
         const struct acd_kext_ops ops = {.call = post, .now_ns = now_ns};
         struct acd_core core = {acd_kext_create(&ops, &a)};
         struct acd_device dev = {&core, acd_sync_provider_create(&be)};
         struct util_sync_provider *p = dev.sync;
         a.p = p->clone(p);
         uint32_t h[4];
         for (unsigned i = 0; i < 4; i++)
            assert(!p->create(p, 0, &h[i]));
         a.victim = h[2];
         assert(!acd_sync_cs_attach(p, h[0], 0, 37, 1 - engine));
         assert(!acd_sync_cs_attach(p, h[3], 0, 38, 1 - engine));
         struct drm_amdgpu_cs_chunk_ib ib = {.ib_bytes = 32, .va_start = 0x10000, .ip_type = engine};
         struct drm_amdgpu_cs_chunk_sem wait[] = {{.handle = h[0]}, {.handle = h[3]}}, out[] = {{.handle = h[1]}, {.handle = h[2]}};
         struct drm_amdgpu_cs_chunk chunks[] = {
            {AMDGPU_CHUNK_ID_IB, sizeof(ib)/4, (uintptr_t)&ib},
            {AMDGPU_CHUNK_ID_SYNCOBJ_IN, (mode >= 3 ? sizeof(wait) : sizeof(wait[0]))/4, (uintptr_t)wait},
            {AMDGPU_CHUNK_ID_SYNCOBJ_OUT, sizeof(out)/4, (uintptr_t)&out},
         };
         uint64_t ptr[] = {(uintptr_t)&chunks[0], (uintptr_t)&chunks[1], (uintptr_t)&chunks[2]};
         union drm_amdgpu_cs cs = {.in = {.ctx_id = 1, .num_chunks = 3, .chunks = (uintptr_t)ptr}};
         int rc = acd_cmd_cs(&dev, &cs);
         int expected = mode == 1 ? -EINVAL : mode == 2 ? -ECANCELED : mode >= 4 ? -ETIME : 0;
         assert(rc == expected);
         assert(a.waits == (mode == 3 || mode == 4 ? 2 : 1));
         assert(a.submits == (mode != 1 && mode < 4));
         if (!rc)
            assert(cs.out.handle == 39);
         for (unsigned i = 1; i <= 2; ++i)
            assert(acd_sync_cs_wait_ready(p, h[i], 0, 0, engine) == (rc ? -ETIME : 0));
         a.p->finalize(a.p);
         p->finalize(p);
         acd_kext_destroy(core.kext);
      }
   }
   puts("Eight dependency deadline checks across both engines");
   puts("Six full CS paths bound both signal handles before and after posting");
}
