from peer import compare, diagnose, make, Path
from tempfile import TemporaryDirectory
import shutil


def reject(func,*args):
    try:
        func(*args)
    except ValueError:
        return
    raise AssertionError('accepted invalid evidence')


def test():
    yes=lambda keys:dict.fromkeys(keys.split(),True)
    wifi=yes('pci driver_seen interface_seen running ipv4 global_ipv6')
    bt=yes('usb airport_service firmware_loaded transport_seen')
    bt['legacy_service']=False
    links=dict(mode='links',internet_tested=False,mt7922=wifi,bt_13d3_3585=bt)
    peer=yes('present up running local_v6 continuous tx rx')
    assert diagnose(links,peer)['two_way_activity']
    for row,field,keys in [(wifi,'wlan','pci driver_seen interface_seen running'),
                           (bt,'bt','usb airport_service firmware_loaded transport_seen'),
                           (peer,'awdl','present up running local_v6 continuous')]:
        for k in keys.split():
            row[k]=1
            reject(diagnose,links,peer)
            row[k]=False
            assert diagnose(links,dict(peer,tx=False,rx=False))[field+'_unconfirmed']==k
            row[k]=True
    bt['firmware_loaded']=None
    assert diagnose(links,peer)['bt_unconfirmed']=='firmware_loaded'
    bt['legacy_service']=True
    reject(diagnose,links,peer)
    bt['legacy_service']=False
    reject(diagnose,links,dict(peer,continuous=False))
    with TemporaryDirectory() as td:
        src=Path(td)/'a'
        dst=Path(td)/'b'
        make(src)
        shutil.copytree(src,dst)
        reject(compare,src,src)
        assert compare(src,dst)==dict(x5_to_mac_match=True,mac_to_x5_match=True,transport_verified=False)
        a=dst/'from-x5.bin'
        a.write_bytes((dst/'from-mac.bin').read_bytes())
        assert not compare(src,dst)['x5_to_mac_match']
        a.write_bytes(b'')
        reject(compare,src,dst)
    print('13 missing and 13 malformed states, unknown firmware, mixed services and file controls passed')


if __name__=='__main__':
    test()
