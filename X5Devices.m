// Read-only IOService plane survey. Emits only booleans, no registry dump.
#import <Foundation/Foundation.h>
#import <IOKit/IOKitLib.h>
#include <stdio.h>
#include <string.h>
#include <unistd.h>
#import <CoreAudio/CoreAudio.h>
#include "X5Audio.h"
#include <stdlib.h>
static int endpoint(int input){
    AudioObjectPropertyAddress key={input?kAudioHardwarePropertyDefaultInputDevice:
        kAudioHardwarePropertyDefaultOutputDevice,kAudioObjectPropertyScopeGlobal,kAudioObjectPropertyElementMain};
    AudioDeviceID dev=kAudioObjectUnknown;
    UInt32 bytes=sizeof dev,channels=0;Float64 rate=0;
    if(AudioObjectGetPropertyData(kAudioObjectSystemObject,&key,0,NULL,&bytes,&dev) ||
        dev==kAudioObjectUnknown || bytes!=sizeof dev)return 0;
    key.mSelector=kAudioDevicePropertyNominalSampleRate;
    bytes=sizeof rate;
    if(AudioObjectGetPropertyData(dev,&key,0,NULL,&bytes,&rate) || bytes!=sizeof rate)return 0;
    key.mSelector=kAudioDevicePropertyStreamConfiguration;
    key.mScope=input?kAudioDevicePropertyScopeInput:kAudioDevicePropertyScopeOutput;
    const size_t prefix=offsetof(AudioBufferList,mBuffers);
    if(AudioObjectGetPropertyDataSize(dev,&key,0,NULL,&bytes) || bytes<prefix || bytes>65536)return 0;
    const UInt32 capacity=bytes;
    AudioBufferList *list=calloc(1,bytes);
    if(!list)return 0;
    if(!AudioObjectGetPropertyData(dev,&key,0,NULL,&bytes,list) && bytes<=capacity && bytes>=prefix &&
       x5_channels(list->mNumberBuffers,bytes,prefix,sizeof(AudioBuffer))){
        for(UInt32 i=0;i<list->mNumberBuffers;i++){
            UInt32 n=list->mBuffers[i].mNumberChannels;
            if(n>UINT32_MAX-channels){channels=0;break;}
            channels+=n;
        }
    }
    free(list);
    if(!channels || !x5_audio_rate(rate))return 0;
    printf("{\"audio\":\"%s\",\"channels\":%u,\"nominal_hz\":%u}\n",input?"input":"output",
        (unsigned)channels,x5_audio_rate(rate));
    return 1;
}
static unsigned number(io_registry_entry_t e,CFStringRef key){
    id value=CFBridgingRelease(IORegistryEntryCreateCFProperty(e,key,kCFAllocatorDefault,0));
    if([value isKindOfClass:NSNumber.class])return [value unsignedIntValue];
    if([value isKindOfClass:NSData.class] && ([value length]==4 || [value length]==2)){
        unsigned x=0;
        [value getBytes:&x length:[value length]];
        return x;
    }
    return UINT32_MAX;
}
static bool has(io_registry_entry_t e,const char *type){
    io_iterator_t it=IO_OBJECT_NULL;
    if(IORegistryEntryCreateIterator(e,kIOServicePlane,kIORegistryIterateRecursively,&it))return false;
    bool hit=false;
    for(io_object_t item;(item=IOIteratorNext(it));){
        hit=IOObjectConformsTo(item,type);
        IOObjectRelease(item);
        if(hit)break;
    }
    IOObjectRelease(it);
    return hit;
}
static unsigned scan(void){
    unsigned state=0;
    io_iterator_t it=IO_OBJECT_NULL;
    if(IOServiceGetMatchingServices(kIOMainPortDefault,IOServiceMatching("IOService"),&it))return UINT32_MAX;
    for(io_object_t e;(e=IOIteratorNext(it));){
        if(IOObjectConformsTo(e,"IOPCIDevice")){
            unsigned v=number(e,CFSTR("vendor-id")),d=number(e,CFSTR("device-id"));
            if(v==0x14c3 && d==0x7922){
                state|=1;
                if(has(e,"IOPCIEDeviceWrapper"))state|=2;
                if(has(e,"AirportItlwm"))state|=4;
                if(has(e,"IONetworkInterface"))state|=8;
            }
            if(number(e,CFSTR("layout-id"))==21 && has(e,"AppleHDAController"))state|=256;
        }
        if(IOObjectConformsTo(e,"IOUSBHostDevice")){
            unsigned v=number(e,CFSTR("idVendor")),d=number(e,CFSTR("idProduct"));
            if(v==0x13d3 && d==0x3585){
                state|=16;
                if(has(e,"SimpleMtkBtFw"))state|=32;
                if(has(e,"IOBluetoothHCIController") || has(e,"IOBluetoothHostControllerUSBTransport"))state|=64;
            }
            if(v==0x04f2 && d==0xb7dd)state|=128;
        }
        if(IOObjectConformsTo(e,"IOHDACodecDevice") && number(e,CFSTR("IOHDACodecVendorID"))==0x14f11f87)state|=512;
        if(IOObjectConformsTo(e,"IOACPIPlatformDevice")){
            io_name_t name={};
            if(!IORegistryEntryGetName(e,name) && !strcmp(name,"TPAD")){
                state|=1024;
                if(has(e,"VoodooI2CHIDDevice"))state|=2048;
                if(has(e,"AppleMultitouchTrackpadHIDEventDriver"))state|=4096;
            }
        }
        IOObjectRelease(e);
    }
    if(!IOIteratorIsValid(it))state=UINT32_MAX;
    IOObjectRelease(it);
    return state;
}
int main(int argc,const char **argv){
    if(argc==2 && !strcmp(argv[1],"--audio")){int in=endpoint(1),out=endpoint(0);return in && out?0:4;}
    if(argc>2 || (argc==2 && strcmp(argv[1],"--watch")))return 2;
    const char *keys[]={"wifi_pci","wifi_wrapper","wifi_driver","wifi_interface","bt_usb","bt_fw_service",
        "bt_transport","camera_usb","hda_layout21","hda_codec","tpad_acpi","tpad_hid","tpad_multitouch"};
    unsigned prev=UINT32_MAX;
    for(unsigned pass=0;pass<(argc==2?30u:1u);pass++){
        if(pass)sleep(2);
        @autoreleasepool{
            const unsigned status=scan();
            if(status==UINT32_MAX){if(argc!=2)return 3;continue;}
            if(status!=prev){
                printf("{\"sample\":%u",pass);
                for(unsigned n=0;n<sizeof(keys)/sizeof(*keys);n++)
                    printf(",\"%s\":%s",keys[n],(status&(1u<<n))?"true":"false");
                puts("}");fflush(stdout);
            }
            prev=status;
        }
    }
    return prev==UINT32_MAX?3:0;
}
