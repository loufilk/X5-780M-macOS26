"""Read-only match checks for locally supplied X5 kext resources, without loading them."""
from pathlib import Path
import json,plistlib,struct,sys
PARTS=('AirportMtkWlan','SimpleMtkBtFw','BlueToolFixup','SimpleMtkBtPatcher','AppleALC','VoodooI2C','VoodooI2CHID')
def check(ok,why):
    if not ok:raise ValueError(why)
def providers(tables):
    def entries(k):return list(tables[k].get('IOKitPersonalities',{}).values())
    def pair(t):return t.get('IOProviderClass'),t.get('IOClass')
    wifi=entries('AirportMtkWlan')
    check(any(pair(t)==('IOPCIDevice','IOPCIEDeviceWrapper') and '0x792214c3' in
        t.get('IOPCIMatch','').lower().split() for t in wifi),'MT7922 wrapper')
    check(any(pair(t)==('IOPCIEDeviceWrapper','AirportItlwm') for t in wifi),'MT7922 controller')
    check(any(t.get('IOClass')=='SimpleMtkBtFw' and (t.get('idVendor'),t.get('idProduct'))==(0x13d3,0x3585)
        for t in entries('SimpleMtkBtFw')),'USB Bluetooth loader')
    for name,kind in (('AppleALC','AppleALC'),('VoodooI2CHID','VoodooI2CHIDDevice'),('VoodooI2C','VoodooI2CACPIController')):
        check(any(t.get('IOClass')==kind for t in entries(name)),name)
def audit(root):
    tables={};ids=set()
    for name in PARTS:
        part=root/(name+'.kext')/'Contents'
        t=plistlib.loads((part/'Info.plist').read_bytes())
        binary=t['CFBundleExecutable']
        check(binary==name,'unexpected executable')
        with (part/'MacOS'/binary).open('rb') as stream:
            magic,cpu,_,kind=struct.unpack('<4I',stream.read(16))
        check((magic,cpu,kind)==(0xfeedfacf,0x1000007,11),'expected thin x86_64 kext '+name)
        check(t['CFBundleIdentifier'] not in ids,'duplicate bundle identifier')
        ids.add(t['CFBundleIdentifier']);tables[name]=t
    providers(tables)
    return {'thin_x86_64':len(ids),'wifi_chain':['IOPCIDevice','IOPCIEDeviceWrapper','AirportItlwm'],
        'bluetooth_candidate':'13d3:3585','installation_performed':False,'scope':'static matching, no device access'}
if __name__=='__main__':print(json.dumps(audit(Path(sys.argv[1])),indent=2))
