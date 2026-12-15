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
// Constant-rate borrowed NV12 / HEVC Main10 P010 frames. Retain the
// compressed sample in the callback to use it after the callback returns.
// Hardware-required mode never silently selects software. No device selected by ID.
enum { X5_H264=0, X5_HEVC=1 };
typedef int (*X5Compressed)(void *context,CMSampleBufferRef sample);
typedef struct { unsigned packets; int vtHardware; } X5EncodeReport;
__attribute__((visibility("default")))
int X5EncodeFrames(CVPixelBufferRef const *images,size_t count,unsigned codec,unsigned fps,
                   unsigned requireHardware,X5Compressed output,void *context,X5EncodeReport *report);
#ifdef __cplusplus
}
#endif
