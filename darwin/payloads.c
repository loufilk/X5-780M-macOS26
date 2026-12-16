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

int main(void)
{
   atomic_payloads();
   return 0;
}
