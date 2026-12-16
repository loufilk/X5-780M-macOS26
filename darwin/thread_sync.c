// SPDX-License-Identifier: MIT
// Both threads use the real Darwin provider. Only hardware progress is simulated.
#include <assert.h>
#include <errno.h>
#include <pthread.h>
#include <stdatomic.h>
#include <stdio.h>
#include <time.h>
#include "drm-uapi/drm.h"
#include "ac_darwin_drm.h"
#include "ac_darwin_kext.h"
#include "util/u_sync_provider.h"

enum { ROUNDS = 2048, SOURCE = 0, COPY = 1, BINARY = 2, ACK = 3 };
struct pair {
   struct util_sync_provider *sender, *receiver;
   uint32_t h[4];
   atomic_uint published, retired;
};

static int64_t deadline(void)
{
   struct timespec t;
   assert(!clock_gettime(CLOCK_MONOTONIC, &t));
   return (int64_t)t.tv_sec * 1000000000 + t.tv_nsec + 5000000000ll;
}

static int complete(void *ctx, uint64_t seq, uint64_t ns, bool *busy, uint64_t *done)
{
   struct pair *pair = ctx;
   assert(ns <= 20000000 && seq == atomic_load(&pair->published));
   assert(atomic_fetch_add(&pair->retired, 1) == seq - 1);
   *busy = false;
   *done = seq;
   return 0;
}

static void *sender(void *ctx)
{
   struct pair *a = ctx;
   struct util_sync_provider *p = a->sender;
   for (uint64_t i = 1; i <= ROUNDS; ++i) {
      const struct acd_cs_sync batch[] = {
         {.handle = a->h[SOURCE], .point = i, .timeline = true},
         {.handle = a->h[BINARY]},
      };
      atomic_store(&a->published, i);
      assert(!acd_sync_cs_batch(p, batch, 2, i, i & 1));
      assert(!p->transfer(p, a->h[COPY], 2*i, a->h[BINARY], 0, 0));
      assert(!p->timeline_wait(p, &a->h[ACK], &i, 1, deadline(),
                               DRM_SYNCOBJ_WAIT_FLAGS_WAIT_FOR_SUBMIT, NULL));
      assert(atomic_load(&a->retired) == i);
      assert(!p->reset(p, a->h + BINARY, 1));
   }
   return NULL;
}

static void *receiver(void *ctx)
{
   struct pair *a = ctx;
   struct util_sync_provider *p = a->receiver;
   unsigned available = DRM_SYNCOBJ_WAIT_FLAGS_WAIT_ALL | DRM_SYNCOBJ_WAIT_FLAGS_WAIT_AVAILABLE |
                        DRM_SYNCOBJ_WAIT_FLAGS_WAIT_FOR_SUBMIT;
   for (uint64_t i = 1; i <= ROUNDS; ++i) {
      uint64_t v[] = {i, 2*i, 0}, last[2];
      assert(!p->timeline_wait(p, a->h, v, 3, deadline(), available, NULL));
      assert(!p->query(p, a->h, last, 2, DRM_SYNCOBJ_QUERY_FLAGS_LAST_SUBMITTED));
      assert(last[0] == i && last[1] == 2*i);
      assert(!acd_sync_cs_wait_ready(p, a->h[COPY], 2*i, 0, i & 1));
      assert(atomic_load(&a->retired) == i - 1);
      assert(!acd_sync_cs_wait_ready(p, a->h[BINARY], 0, 5000000000ull, 1-(i & 1)));
      assert(!p->timeline_wait(p, a->h, v, 3, 0, DRM_SYNCOBJ_WAIT_FLAGS_WAIT_ALL, NULL));
      assert(!p->timeline_signal(p, a->h + ACK, &i, 1));
   }
   return NULL;
}

int main(void)
{
   struct pair a = {0};
   const struct acd_sync_backend be = {.ctx = &a, .wait_seq = complete};
   a.sender = acd_sync_provider_create(&be);
   assert(a.sender);
   a.receiver = a.sender->clone(a.sender);
   assert(a.receiver);
   for (unsigned i = 0; i < 4; ++i)
      assert(!a.sender->create(a.sender, 0, a.h+i));
   pthread_t tx, rx;
   assert(!pthread_create(&rx, NULL, receiver, &a));
   assert(!pthread_create(&tx, NULL, sender, &a));
   assert(!pthread_join(tx, NULL) && !pthread_join(rx, NULL));
   assert(atomic_load(&a.published) == ROUNDS && atomic_load(&a.retired) == ROUNDS);
   a.sender->finalize(a.sender);
   for (unsigned i = 0; i < 4; ++i)
      assert(!a.receiver->destroy(a.receiver, a.h[i]));
   a.receiver->finalize(a.receiver);
   puts("2048 threaded timeline, binary and transfer exchanges retired in order");
}
