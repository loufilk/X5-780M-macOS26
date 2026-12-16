"""Check X5Devices --links plus X5Peer, or compare two manually exchanged files."""
import argparse
import hashlib
import json
from pathlib import Path
import secrets

SIZE=262144


def flags(row, keys, optional=None):
    if type(row) is not dict:
        raise ValueError('missing report')
    for name in keys.split():
        if name not in row or not (type(row[name]) is bool or (name==optional and row[name] is None)):
            raise ValueError('invalid '+name)


def diagnose(links, peer):
    if links.get('mode')!='links' or links.get('internet_tested') is not False:
        raise ValueError('need X5Devices --links')
    wlan=links['mt7922']
    bt=links['bt_13d3_3585']
    flags(wlan,'pci driver_seen interface_seen running ipv4 global_ipv6')
    flags(bt,'usb legacy_service airport_service firmware_loaded transport_seen','firmware_loaded')
    flags(peer,'present up running local_v6 continuous tx rx')
    if bt['legacy_service'] and bt['airport_service']:
        raise ValueError('mixed Bluetooth services')
    if (peer['tx'] or peer['rx']) and not peer['continuous']:
        raise ValueError('counter discontinuity')
    def first(row,keys):
        return next((name for name in keys.split() if row[name] is not True),None)
    wifi=first(wlan,'pci driver_seen interface_seen running')
    bluetooth=first(bt,'usb airport_service firmware_loaded transport_seen')
    awdl=first(peer,'present up running local_v6 continuous')
    return dict(wlan_unconfirmed=wifi, ip_seen=wlan['ipv4'] or wlan['global_ipv6'],
                bt_unconfirmed=bluetooth, legacy=bt['legacy_service'], awdl_unconfirmed=awdl,
                two_way_activity=not awdl and peer['tx'] and peer['rx'],
                pairing_tested=False, airdrop_verified=False)


def make(directory):
    directory.mkdir(exist_ok=False)
    for label in ('from-x5','from-mac'):
        with (directory/(label+'.bin')).open('xb') as dst:
            dst.write(secrets.token_bytes(SIZE))


def compare(sent, received):
    def digest(path):
        if path.is_symlink() or not path.is_file() or path.stat().st_size!=SIZE:
            raise ValueError('missing or wrong test file')
        with path.open('rb') as src:
            data=src.read(SIZE+1)
        if len(data)!=SIZE:
            raise ValueError('file changed')
        return hashlib.sha256(data).digest()
    paths=[d/(label+'.bin') for d in (sent,received) for label in ('from-x5','from-mac')]
    if any(a.samefile(b) for i,a in enumerate(paths) for b in paths[:i]):
        raise ValueError('distinct copies required')
    a,b,c,d=map(digest,paths)
    if a==b:
        raise ValueError('direction markers identical')
    return dict(x5_to_mac_match=a==c, mac_to_x5_match=b==d, transport_verified=False)


if __name__=='__main__':
    p=argparse.ArgumentParser(description=__doc__)
    sub=p.add_subparsers(dest='command',required=True)
    for op,names in [('make',['directory']),('compare',['sent','received']),('check',['links','peer'])]:
        q=sub.add_parser(op)
        for name in names:
            q.add_argument(name,type=Path)
    a=p.parse_args()
    if a.command=='make':
        make(a.directory)
    elif a.command=='check':
        print(json.dumps(diagnose(json.loads(a.links.read_bytes()),json.loads(a.peer.read_bytes()))))
    else:
        result=compare(a.sent,a.received)
        print(json.dumps(result))
        if not result['x5_to_mac_match'] or not result['mac_to_x5_match']:
            raise SystemExit(1)
