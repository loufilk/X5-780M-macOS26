import unittest
from devices26 import providers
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
