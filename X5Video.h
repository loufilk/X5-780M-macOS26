#pragma once
#include <CoreMedia/CoreMedia.h>
#include <CoreVideo/CoreVideo.h>
#ifdef __cplusplus
extern "C" {
#endif
// One self-contained progressive GOP, one compressed picture per CMSampleBuffer.
// Submit in decode order, with a sync sample first. Buffers are borrowed.
// The callback may run on a VT worker. Retain the CVPixelBuffer to keep it.
typedef int (*X5Output)(void *ctx,CVPixelBufferRef image,CMTime pts);
enum { X5_SYSTEM=0, X5_VCN=1, X5_VCN_THEN_SYSTEM=2 };
typedef struct { uint32_t path,frames; int32_t vcnStatus; int vtHardware; } X5VideoReport;
__attribute__((visibility("default")))
int X5DecodeGOP(CMSampleBufferRef const *samples,size_t count,unsigned policy,
                X5Output output,void *ctx,X5VideoReport *report);
#ifdef __cplusplus
}
#endif
