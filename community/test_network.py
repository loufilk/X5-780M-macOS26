"""Exercise the release archives locally, including wrong variants and component mixes."""
import argparse
from copy import deepcopy
from io import BytesIO
from pathlib import Path
import plistlib
import tempfile
import zipfile
from network import BUNDLES, ETH, FW, LAYOUT, LIB, PATCH, PIN, WLAN, check, construct, load_archive, package, personality, validate_set


def test(archives, work):
    rejected=0

    def refuse(run, *args):
        nonlocal rejected
        try:
            run(*args)
        except ValueError:
            rejected+=1
            return
        raise AssertionError('unexpected acceptance '+run.__name__)

    with tempfile.TemporaryDirectory(dir=work) as temp:
        tmp=Path(temp)
        source=tmp/'inputs'
        source.mkdir()
        for role, bundles in BUNDLES.items():
            raw=load_archive(archives,role)
            path=source/PIN[role]['name']
            path.write_bytes(raw[:-1])
            refuse(load_archive,source,role)
            path.write_bytes(raw[:-1]+bytes([raw[-1]^1]))
            refuse(load_archive,source,role)
            path.write_bytes(raw)
            with zipfile.ZipFile(BytesIO(raw)) as archive:
                for name in bundles:
                    member,=[s for s in archive.namelist() if s.endswith(name+'/Contents/Info.plist')]
                    original=plistlib.loads(archive.read(member))
                    for field in ['CFBundleIdentifier','CFBundleVersion']:
                        changed=deepcopy(original)
                        changed[field]='incorrect'
                        refuse(personality,name,changed)
                    changed=deepcopy(original)
                    rows=changed['IOKitPersonalities']
                    if name==WLAN:
                        rows['itlwm']['IOPCIPrimaryMatch']='0x061614c3'
                    elif name==FW:
                        for row in rows.values():
                            if row.get('idProduct')==0x3585:
                                row['idProduct']=0
                    elif name==ETH:
                        rows['yt6801']['IOPCIPrimaryMatch']='0x68011d05'
                    elif name==PATCH:
                        changed['OSBundleLibraries']['as.vit9696.Lilu']='0.0.0'
                    refuse(personality,name,changed)
        bundle=tmp/'profiles'
        records=package(source,bundle)
        refuse(package,source,bundle)
        refuse(package,source,tmp/'EFI')
        refuse(package,source,source/'out')
        for mode in LAYOUT:
            _,checked=construct(bundle/mode,mode)
            check(records[mode]==checked,'round trip')
            modules=[m['bundle'] for m in checked['modules']]
            deps=checked['independent_prerequisites']
            for extra in ['SimpleMtkWlan.kext','SimpleMtkBtFw.kext','SimpleMtkBtPatcher.kext',
                          'BlueToolFixup.kext','MtkWirelessBT.kext',modules[0]]:
                refuse(validate_set,mode,modules+[extra],deps)
            refuse(validate_set,mode,modules[:-1],deps)
        members=[WLAN,PATCH,FW]
        refuse(validate_set,'continuity',members,[])
        refuse(validate_set,'continuity',[WLAN,FW,PATCH],[LIB])
        check(records['continuity']['modules'][0]['executable_sha256'] !=
              records['wifi-only']['modules'][0]['executable_sha256'],'missing variant distinction')
        full=source/PIN['full']['name']
        wifi=source/PIN['wifi']['name']
        full.write_bytes(wifi.read_bytes())
        refuse(package,source,tmp/'mixed')
        check(not (tmp/'mixed').exists(),'output on failure')
    print('4 archives, 3 isolated profiles,',rejected,'negative cases, no installation')


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('archives',type=Path)
    parser.add_argument('scratch',type=Path)
    args=parser.parse_args()
    test(args.archives.resolve(strict=True),args.scratch.resolve(strict=True))
