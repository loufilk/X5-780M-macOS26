// SPDX-License-Identifier: MIT
// Inventory only. No input unit, capture session, authorization request or routing change.
#import <AVFoundation/AVFoundation.h>
#include <CoreAudio/CoreAudio.h>
#include <stdio.h>
#include "../X5Audio.h"

static int readKey(AudioObjectID device,UInt32 key,UInt32 scope,void *out,UInt32 size){
    AudioObjectPropertyAddress a={key,scope,kAudioObjectPropertyElementMain};
    UInt32 n=size;
    return !AudioObjectGetPropertyData(device,&a,0,NULL,&n,out) && n==size;
}
static void *list(AudioObjectID dev,UInt32 key,UInt32 scope,UInt32 *bytes){
    AudioObjectPropertyAddress a={key,scope,kAudioObjectPropertyElementMain};
    UInt32 n=0;
    if(AudioObjectGetPropertyDataSize(dev,&a,0,NULL,&n) || !n || n>65536)return NULL;
    const UInt32 cap=n;
    void *data=calloc(1,n);
    if(!data)return NULL;
    if(AudioObjectGetPropertyData(dev,&a,0,NULL,&n,data) || n>cap){free(data);return NULL;}
    *bytes=n;
    return data;
}
static int countChannels(AudioObjectID dev,UInt32 scope){
    UInt32 bytes;
    AudioBufferList *p=list(dev,kAudioDevicePropertyStreamConfiguration,scope,&bytes);
    int result=-1;
    if(p && bytes>=offsetof(AudioBufferList,mBuffers) &&
       x5_channels(p->mNumberBuffers,bytes,offsetof(AudioBufferList,mBuffers),sizeof(AudioBuffer))){
        result=0;
        for(UInt32 i=0;i<p->mNumberBuffers;i++){
            UInt32 c=p->mBuffers[i].mNumberChannels;
            if(c>65536u-(unsigned)result){result=-1;break;}
            result+=(int)c;
        }
    }
    free(p);
    return result;
}
static int advertised(AudioObjectID dev,double hz){
    UInt32 bytes=0;
    AudioValueRange *p=list(dev,kAudioDevicePropertyAvailableNominalSampleRates,
                            kAudioObjectPropertyScopeGlobal,&bytes);
    int result=-1;
    if(p && bytes && !(bytes%sizeof(*p))){
        result=0;
        for(unsigned i=0;i<bytes/sizeof(*p);i++)
            if(p[i].mMinimum<=hz && hz<=p[i].mMaximum)result=1;
    }
    free(p);
    return result;
}
static const char *permission(AVMediaType media){
    switch([AVCaptureDevice authorizationStatusForMediaType:media]){
        case AVAuthorizationStatusNotDetermined:return "undetermined";
        case AVAuthorizationStatusAuthorized:return "authorized";
        case AVAuthorizationStatusDenied:return "denied";
        case AVAuthorizationStatusRestricted:return "restricted";
        default:return "unknown";
    }
}
int main(void){
    @autoreleasepool{
        const UInt32 globals=kAudioObjectPropertyScopeGlobal;
        UInt32 bytes=0;
        AudioDeviceID *devs=list(kAudioObjectSystemObject,kAudioHardwarePropertyDevices,globals,&bytes);
        if(!devs || !bytes || bytes%sizeof(*devs)){free(devs);return 4;}
        printf("{\"mic_permission\":\"%s\",\"camera_permission\":\"%s\",\"routes\":[",
               permission(AVMediaTypeAudio),permission(AVMediaTypeVideo));
        unsigned visible=0;
        for(unsigned i=0;i<bytes/sizeof(*devs);i++){
            UInt32 bus=0,alive=0;Float64 rate=0;
            const AudioDeviceID d=devs[i];
            if(!readKey(d,kAudioDevicePropertyTransportType,globals,&bus,sizeof bus))continue;
            const char *kind=bus==kAudioDeviceTransportTypeBuiltIn?"internal":
                bus==kAudioDeviceTransportTypeUSB?"usb":bus==kAudioDeviceTransportTypeBluetooth?"bt":
                bus==kAudioDeviceTransportTypeBluetoothLE?"ble":NULL;
            if(!kind)continue;
            int live=readKey(d,kAudioDevicePropertyDeviceIsAlive,globals,&alive,sizeof alive)?!!alive:-1;
            int hz=readKey(d,kAudioDevicePropertyNominalSampleRate,globals,&rate,sizeof rate)?(int)x5_audio_rate(rate):-1;
            printf("%s{\"bus\":\"%s\",\"alive\":%d,\"in\":%d,\"out\":%d,\"hz\":%d,\"hz44100\":%d,\"hz48000\":%d}",
                   visible++?",":"",kind,live,countChannels(d,kAudioObjectPropertyScopeInput),
                   countChannels(d,kAudioObjectPropertyScopeOutput),hz,advertised(d,44100),advertised(d,48000));
        }
        free(devs);
        puts("],\"capture_started\":false}");
        return 0;
    }
}
