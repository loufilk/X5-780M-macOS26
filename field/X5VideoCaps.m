// SPDX-License-Identifier: MIT
#include <VideoToolbox/VideoToolbox.h>
#include <stdio.h>
static void check(CFArrayRef list,CMVideoCodecType codec,const char *label){
    unsigned hw=0,unknown=0;
    if(list)for(CFIndex i=0;i<CFArrayGetCount(list);i++){
        CFDictionaryRef row=CFArrayGetValueAtIndex(list,i);
        if(!row || CFGetTypeID(row)!=CFDictionaryGetTypeID())continue;
        CFNumberRef key=CFDictionaryGetValue(row,kVTVideoEncoderList_CodecType);
        int64_t kind=0;
        if(!key || CFGetTypeID(key)!=CFNumberGetTypeID() ||
           !CFNumberGetValue(key,kCFNumberSInt64Type,&kind) || kind!=codec)continue;
        CFBooleanRef hardware=CFDictionaryGetValue(row,kVTVideoEncoderList_IsHardwareAccelerated);
        if(!hardware || CFGetTypeID(hardware)!=CFBooleanGetTypeID())++unknown;
        else hw+=!!CFBooleanGetValue(hardware);
    }
    printf("{\"codec\":\"%s\",\"decode_advertised\":%s,\"encoder_list\":%s,"
           "\"hardware_encoders\":%u,\"unspecified\":%u,\"frames_tested\":0}\n",
           label,VTIsHardwareDecodeSupported(codec)?"true":"false",list?"true":"false",hw,unknown);
}
int main(void){
    CFArrayRef encoders=NULL;
    const OSStatus status=VTCopyVideoEncoderList(NULL,&encoders);
    CFArrayRef entries=status?NULL:encoders;
    check(entries,kCMVideoCodecType_H264,"h264");
    check(entries,kCMVideoCodecType_HEVC,"hevc");
    check(entries,kCMVideoCodecType_VP9,"vp9");
    check(entries,kCMVideoCodecType_AV1,"av1");
    if(encoders)CFRelease(encoders);
    return entries?0:4;
}
