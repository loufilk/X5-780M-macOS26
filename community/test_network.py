"""Exercise the release archives locally, including wrong variants and component mixes."""
import argparse, json, subprocess, sys
from copy import deepcopy
from unittest.mock import Mock
from io import BytesIO
from pathlib import Path
import plistlib
import tempfile
import zipfile
if not __package__:
    sys.path.insert(0, str(Path(__file__).resolve().parents[1]))
from community.fetch import ReleaseRedirect, fetch
from community.network import BUNDLES, ETH, FW, LAYOUT, LIB, PATCH, PIN, WLAN, check, audit_profile, construct, load_archive, package, personality, validate_set


def exercise(archives, work):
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
        for url in ('http://github.com/example','https://github.com.example.org/file'):
            refuse(ReleaseRedirect().redirect_request,None,None,302,'',{},url)
        for mode in LAYOUT:
            _,checked=construct(bundle/mode,mode)
            check(records[mode]==checked,'round trip')
            sub=bundle/mode
            # Fake every response. Host tests must remain offline.
            opener=Mock()
            blobs=[(sub/PIN[role]['name']).read_bytes() for role in LAYOUT[mode]]
            opener.open.side_effect=[BytesIO(blob) for blob in blobs]
            check(fetch(mode,tmp/('fetch-'+mode),opener)=={mode:checked},'pinned fetch')
            requested=[call.args[0].full_url for call in opener.open.call_args_list]
            check(requested==[PIN[role]['url'] for role in LAYOUT[mode]],'unexpected request')
            bad=tmp/('bad-'+mode)
            for corrupt in (blobs[-1][:-1],blobs[-1]+b'!',bytes(len(blobs[-1]))):
                opener.open.side_effect=[BytesIO(blob) for blob in blobs[:-1]+[corrupt]]
                refuse(fetch,mode,bad,opener)
                check(not bad.exists(),'partial download published')
            cli=Path(__file__).resolve().parents[1]/'devices26.py'
            check(json.loads(subprocess.check_output(
                [sys.executable,'-B',cli,sub,'--profile',mode],timeout=30))==checked,'public audit')
            single=tmp/('only-'+mode)
            check(package(sub,single,mode)=={mode:checked},'one profile from only its inputs')
            check(list(single.iterdir())==[single/mode],'unexpected sibling profile')
            for wrong in set(LAYOUT)-{mode}:
                refuse(audit_profile,sub,wrong)
            marker=sub/'SimpleMtkBtFw.kext'
            marker.mkdir()
            refuse(audit_profile,sub,mode)
            marker.rmdir()
            manifest=sub/'profile.json'
            original=manifest.read_bytes()
            manifest.write_bytes(original.replace(b'"installed": false',b'"installed": true'))
            refuse(audit_profile,sub,mode)
            manifest.write_bytes(original)
            archive=sub/checked['archives'][0]['name']
            blob=archive.read_bytes()
            archive.write_bytes(blob[:-1]+bytes([blob[-1]^1]))
            refuse(audit_profile,sub,mode)
            archive.write_bytes(blob)
            check(audit_profile(sub,mode)==checked,'restored profile')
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
    exercise(args.archives.resolve(strict=True),args.scratch.resolve(strict=True))
