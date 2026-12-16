import unittest
from devices26 import audit, providers
from pathlib import Path
import plistlib, tempfile
from community.network import LAYOUT, PIN, BUNDLES, LIB, validate_set
def personalities(*entries):
    return {'IOKitPersonalities':{str(i):e for i,e in enumerate(entries)}}
def sample():
    return {'AirportMtkWlan':personalities(
        dict(IOProviderClass='IOPCIDevice',IOClass='IOPCIEDeviceWrapper',IOPCIMatch='0x792214c3'),
        dict(IOProviderClass='IOPCIEDeviceWrapper',IOClass='AirportItlwm')),
        'SimpleMtkBtFw':personalities(dict(IOClass='SimpleMtkBtFw',idVendor=0x13d3,idProduct=0x3585)),
        'AppleALC':personalities(dict(IOClass='AppleALC')),
        'VoodooI2CHID':personalities(dict(IOClass='VoodooI2CHIDDevice')),
        'VoodooI2C':personalities(dict(IOClass='VoodooI2CACPIController'))}
class Providers(unittest.TestCase):
    def test_network_layouts(self):
        self.assertEqual(set(LAYOUT),{'wifi-only','continuity','ethernet'})
        self.assertEqual(set(PIN),{key for keys in LAYOUT.values() for key in keys})
        self.assertNotEqual(PIN['wifi']['sha256'],PIN['full']['sha256'])
        for mode,keys in LAYOUT.items():
            modules=[m for role in keys for m in BUNDLES[role]]
            deps=[LIB] if mode=='continuity' else []
            validate_set(mode,modules,deps)
            for bad in ('SimpleMtkBtFw.kext','BlueToolFixup.kext',modules[0]):
                with self.assertRaises(ValueError):validate_set(mode,modules+[bad],deps)
    def test_mixed_r9(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d)
            for name in ['AirportMtkBtFw','AirportMtkBtPatcher','SimpleMtkWlan']:
                entry=root/(name+'.kext')
                entry.mkdir()
                with self.assertRaisesRegex(ValueError,'mixed legacy'):audit(root)
                entry.rmdir()
    def test_modern_wlan_with_legacy(self):
        with tempfile.TemporaryDirectory() as d:
            root=Path(d)
            part=root/'AirportMtkWlan.kext'/'Contents'
            part.mkdir(parents=True)
            (part/'Info.plist').write_bytes(plistlib.dumps({'CFBundleVersion':'2.4.6'}))
            with self.assertRaisesRegex(ValueError,'legacy Bluetooth'):audit(root)
    def test_chain(self):
        providers(sample())
        for part,index,name,value in (
            ('AirportMtkWlan','0','IOPCIMatch','0x792214c30'),
            ('AirportMtkWlan','1','IOProviderClass','IOPCIDevice'),
            ('SimpleMtkBtFw','0','idVendor',0x14c3),
            ('SimpleMtkBtFw','0','idProduct',0x3584),
            ('VoodooI2C','0','IOClass','IOService'),
            ('AppleALC','0','IOClass','Unrelated')):
            t=sample()
            t[part]['IOKitPersonalities'][index][name]=value
            with self.subTest(part=part,name=name),self.assertRaises(ValueError):providers(t)
if __name__=='__main__':unittest.main()
