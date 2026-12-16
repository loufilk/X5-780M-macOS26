"""Validate pinned local networking archives. Never execute, install or change boot settings."""
import argparse
from hashlib import sha256
from io import BytesIO
import json
from pathlib import Path
import plistlib
import struct
import tempfile
import zipfile

PIN = json.loads(Path(__file__).with_name('sources.json').read_text(encoding='utf8'))
WLAN = 'AirportMtkWlan.kext'
FW = 'AirportMtkBtFw.kext'
PATCH = 'AirportMtkBtPatcher.kext'
ETH = 'io.miniyv.yt6801ethernet.dext'
LIB = 'Lilu.kext'
LEGACY = {'SimpleMtkBtFw.kext', 'SimpleMtkBtPatcher.kext', 'MtkWirelessBT.kext',
          'SimpleMtkWlan.kext', 'mtkwm.kext'}
LAYOUT = {'wifi-only': ('wifi',), 'continuity': ('full', 'bluetooth'), 'ethernet': ('wired',)}
BUNDLES = {'wifi': (WLAN,), 'full': (WLAN,), 'bluetooth': (PATCH, FW), 'wired': (ETH,)}


def check(ok, msg):
    if not ok:
        raise ValueError(msg)


def load_archive(folder, key):
    item = PIN[key]
    path = folder/item['name']
    check(path.name == item['name'] and path.resolve(strict=True) == path, 'redirected archive')
    check(path.stat().st_size == item['size'], 'unexpected release size')
    raw = path.read_bytes()
    check(sha256(raw).hexdigest() == item['sha256'], 'release SHA-256 mismatch')
    return raw


def personality(name, info):
    rows = info['IOKitPersonalities']
    tag = info['CFBundleIdentifier']
    check(info['CFBundleVersion'] == ('1.0.13' if name == ETH else '2.4.6'), 'version')
    if name == WLAN:
        device, driver = rows['itlwm'], rows['NetworkController']
        check(tag == 'com.flxxxxddd.AirportMtkWlan' and
              device['IOProviderClass'] == 'IOPCIDevice' and
              driver['IOClass'] == 'AirportItlwm' and
              driver['IOProviderClass'] == device['IOClass'] == 'IOPCIEDeviceWrapper' and
              all('0x792214c3' in device[k].lower().split()
                  for k in ('IOPCIMatch','IOPCIPrimaryMatch')), 'MT7922 PCI or wrapper')
        return '14c3:7922'
    if name == FW:
        matches = [r for r in rows.values() if r.get('idVendor') == 0x13d3 and r.get('idProduct') == 0x3585]
        check(tag == 'com.arxusion.AirportMtkBtFw' and len(matches) == 1 and
              matches[0]['IOClass'] == 'AirportMtkBtFw' and
              matches[0]['IOProviderClass'] == 'IOUSBHostDevice', 'MT7922 Bluetooth USB')
        return '13d3:3585'
    if name == PATCH:
        check(tag == 'com.arxusion.AirportMtkBtPatcher' and
              rows['AirportMtkBtPatcher']['IOProviderClass'] == 'IOResources' and
              info['OSBundleLibraries']['as.vit9696.Lilu'] == '1.2.0', 'Bluetooth dependency')
        return 'Lilu >= 1.2.0'
    row = rows['yt6801']
    check(name == ETH and tag == row['IOUserServerName'] == 'io.miniyv.yt6801ethernet' and
          row['IOUserClass'] == 'io_miniyv_yt6801ethernet' and
          row['IOProviderClass'] == 'IOPCIDevice' and row['IOClass'] == 'IOUserNetworkEthernet' and
          row['IOPCIPrimaryMatch'].lower() == '0x68011f0a', 'YT6801 DriverKit identity')
    return '1f0a:6801'


def inspect_bundle(z, name):
    candidates = [p for p in z.namelist() if p.split('/')[-3:] == [name,'Contents','Info.plist']]
    check(len(candidates) == 1, 'bundle path '+name)
    plist = z.read(candidates[0])
    info = plistlib.loads(plist)
    match = personality(name, info)
    exe = info['CFBundleExecutable']
    check(exe.isascii() and exe.replace('_','').replace('.','').isalnum(), 'unexpected executable')
    body = z.read(candidates[0][:-len('Info.plist')]+'MacOS/'+exe)
    check(struct.unpack_from('<4I',body)[:2] == (0xfeedfacf,0x1000007) and
          struct.unpack_from('<I',body,12)[0] == (2 if name == ETH else 11), 'Mach-O type')
    return dict(bundle=name,version=info['CFBundleVersion'],match=match,arch='x86_64',
                executable_sha256=sha256(body).hexdigest(),manifest_sha256=sha256(plist).hexdigest())


def validate_set(mode, modules, prerequisites):
    names = set(modules)
    check(len(names)==len(modules) and not names.intersection(LEGACY), 'duplicate or legacy component')
    expected = [b for role in LAYOUT[mode] for b in BUNDLES[role]]
    check(modules==expected, 'wrong profile, order, or mixed versions')
    check(prerequisites==([LIB] if mode=='continuity' else []), 'unexpected prerequisite')


def construct(folder, mode):
    files, items = {}, []
    prereqs = [LIB] if mode=='continuity' else []
    for key in LAYOUT[mode]:
        raw = load_archive(folder, key)
        with zipfile.ZipFile(BytesIO(raw)) as z:
            check(len(z.namelist())==len(set(z.namelist())) and z.testzip() is None, 'zip contents')
            items.extend(inspect_bundle(z, n) for n in BUNDLES[key])
        # Preserve each original release and its license. No extraction or boot partition output.
        files[PIN[key]['name']] = raw
    validate_set(mode,[s['bundle'] for s in items],prereqs)
    meta = dict(profile=mode, archives=[PIN[k] for k in LAYOUT[mode]], modules=items,
                independent_prerequisites=prereqs, installed=False, hardware_verified=False,
                boot_configuration_included=False)
    return files,meta


def profile_bytes(record):
    return (json.dumps(record,indent=2)+'\n').encode('utf8')


def audit_profile(folder, mode):
    """Rebuild the report from the original ZIPs, never trust declared device matches."""
    check(mode in LAYOUT, 'unknown network profile')
    folder=folder.resolve(strict=True)
    expected={PIN[key]['name'] for key in LAYOUT[mode]} | {'profile.json'}
    entries=list(folder.iterdir())
    check({p.name for p in entries} == expected, 'incomplete or mixed network profile')
    check(all(p.is_file() and not p.is_symlink() for p in entries), 'redirected profile')
    _,record=construct(folder,mode)
    manifest=folder/'profile.json'
    data=profile_bytes(record)
    check(manifest.stat().st_size==len(data) and manifest.read_bytes()==data, 'modified profile manifest')
    return record


def new_directory(dest):
    check(dest.parent.is_dir() and not dest.is_symlink() and not dest.exists(), 'choose a new directory')
    check('efi' not in [p.lower() for p in dest.absolute().parts+dest.resolve().parts],
          'keep outside EFI')
    return dest.resolve()


def package(folder,dest,only=None):
    folder = folder.resolve(strict=True)
    dest=new_directory(dest)
    check(not dest.is_relative_to(folder), 'keep outside source archives')
    check(only is None or only in LAYOUT, 'unknown network profile')
    results={}
    with tempfile.TemporaryDirectory(dir=dest.parent) as tmp:
        output=Path(tmp)/'candidates'
        output.mkdir()
        for mode in (LAYOUT if only is None else [only]):
            blobs, record = construct(folder, mode)
            sub=output/mode
            sub.mkdir()
            for name,body in blobs.items():
                (sub/name).write_bytes(body)
            (sub/'profile.json').write_bytes(profile_bytes(record))
            results[mode]=audit_profile(sub,mode)
        check(not dest.exists(),'output appeared')
        output.rename(dest)
    return results


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archives',type=Path)
    parser.add_argument('new_directory',type=Path)
    parser.add_argument('--profile',choices=LAYOUT)
    args=parser.parse_args()
    print(json.dumps(package(args.archives,args.new_directory,args.profile),indent=2))
