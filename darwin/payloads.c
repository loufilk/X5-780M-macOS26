// SPDX-License-Identifier: MIT
#include <assert.h>
#include <errno.h>
#include <stdio.h>
#include "drm-uapi/drm.h"
#include "ac_darwin_drm.h"
#include "ac_darwin_kext.h"
#include "util/u_sync_provider.h"

static void atomic_payloads(void)
{
   struct util_sync_provider *p = acd_sync_provider_create(NULL);
   assert(p);
   uint32_t valid[17], batch[17];
   uint64_t v[17];
   for (unsigned i = 0; i < 17; ++i)
      assert(!p->create(p, 0, &valid[i]));
   for (unsigned missing = 0; missing < 17; ++missing) {
      for (unsigned i = 0; i < 17; ++i) {
         batch[i] = i == missing ? 0 : valid[i];
         v[i] = i + 1;
      }
      assert(!p->reset(p, valid, 17));
      assert(p->signal(p, batch, 17) == -1 && errno == EINVAL);
      assert(p->wait(p, valid, 17, 0, 0, NULL) == -1 && errno == ETIME);
      assert(!p->signal(p, valid, 17));
      assert(p->reset(p, batch, 17) == -1 && errno == EINVAL);
      assert(!p->wait(p, valid, 17, 0, DRM_SYNCOBJ_WAIT_FLAGS_WAIT_ALL, NULL));
      assert(p->timeline_signal(p, batch, v, 17) == -1 && errno == EINVAL);
      assert(p->query(p, batch, v, 17, 0) == -1 && errno == EINVAL);
      for (unsigned i = 0; i < 17; ++i)
         assert(v[i] == i + 1);
      assert(!p->query(p, valid, v, 17, 0));
      for (unsigned i = 0; i < 17; ++i)
         assert(!v[i]);
   }
   assert(p->signal(p, NULL, 1) == -1 && errno == EINVAL);
   assert(p->reset(p, NULL, 1) == -1 && errno == EINVAL);
   assert(p->timeline_signal(p, valid, NULL, 1) == -1 && errno == EINVAL);
   assert(p->query(p, valid, NULL, 1, 0) == -1 && errno == EINVAL);
   for (unsigned i = 0; i < 17; ++i)
      assert(!p->destroy(p, valid[i]));
   p->finalize(p);
   puts("68 malformed sync batches and 4 null arrays rejected without partial updates");
}

struct availability {
   unsigned calls;
   uint64_t done;
};
static int availability_wait(void *ctx, uint64_t seq, uint64_t ns, bool *busy, uint64_t *done)
{
   struct availability *a = ctx;
   ++a->calls;
   assert(!ns);
   *busy = a->done < seq;
   *done = a->done;
   return 0;
}
static void available_payloads(void)
{
   const unsigned all = DRM_SYNCOBJ_WAIT_FLAGS_WAIT_ALL;
   const unsigned available = DRM_SYNCOBJ_WAIT_FLAGS_WAIT_AVAILABLE | DRM_SYNCOBJ_WAIT_FLAGS_WAIT_FOR_SUBMIT;
   struct availability a = {0};
   struct acd_sync_backend be = {.wait_seq = availability_wait, .ctx = &a};
   struct util_sync_provider *p = acd_sync_provider_create(&be);
   uint32_t h[3], first = UINT32_MAX;
   uint64_t points[] = {12,0,47}, query[3];
   for (unsigned i = 0; i < 3; ++i)
      assert(!p->create(p, 0, &h[i]));
   assert(!acd_sync_cs_attach(p, h[1], 0, 31, 0));
   assert(!acd_sync_cs_attach(p, h[2], 47, 32, 1));
   assert(!p->timeline_wait(p, h, points, 3, 0, available, &first) && first == 1);
   assert(p->timeline_wait(p, h, points, 3, 0, available | all, NULL) == -1 && errno == ETIME);
   assert(!acd_sync_cs_attach(p, h[0], 18, 33, 0));
   assert(!acd_sync_cs_attach(p, h[0], 19, 34, 0));
   assert(!p->timeline_wait(p, h, points, 3, 0, available | all, &first) && first == 0);
   assert(!p->query(p, h, query, 3, DRM_SYNCOBJ_QUERY_FLAGS_LAST_SUBMITTED));
   assert(!a.calls && query[0] == 19 && !query[1] && query[2] == 47);
   assert(p->query(p, h, query, 3, UINT32_MAX) == -1 && errno == EINVAL);
   assert(p->wait(p, h, 3, 0, available, NULL) == -1 && errno == EINVAL);
   assert(p->timeline_wait(p, h, NULL, 3, 0, available, NULL) == -1 && errno == EINVAL);
   assert(p->timeline_wait(p, h, points, 3, 0, all, NULL) == -1 && errno == ETIME);
   assert(a.calls == 1);
   a.done = 32;
   assert(!p->query(p, h, query, 3, 0) && !query[0] && query[2] == 47);
   a.done = 34;
   assert(!p->timeline_wait(p, h, points, 3, 0, all, NULL));
   assert(!p->query(p, h, query, 3, 0) && query[0] == 19 && a.calls == 3);
   p->finalize(p);
   puts("Submitted and completed timeline points separated across two engines");
}

int main(void)
{
   available_payloads();
   atomic_payloads();
   return 0;
}
