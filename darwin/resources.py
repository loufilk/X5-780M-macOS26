"""Import a fixed subset of a locally supplied nullarc archive. Do not take an ICD from it."""
import json,zipfile,re,plistlib,shutil
from pathlib import Path
from pair import LIBRARY,XLATE,local
from source import digest,check
from icd import output
from air import compile_msl
LOCK=json.loads(Path(__file__).with_name('resources.json').read_text())
PREFIX='nullarc-0.4.0-alpha/PhxGPU/'
LOADER='nvmtl/libvulkan.1.4.362.dylib'
def resources(archive,rt,source):
    check(digest(archive)==LOCK['archive'],'unexpected upstream archive')
    with zipfile.ZipFile(archive) as z:
        for name,sha in LOCK['members'].items():
            check(name.startswith('NVMTLDriver.bundle/Contents/') or name==LOADER,'unexpected member')
            dest=rt/name
            check(dest.resolve().is_relative_to(rt.resolve()),'resource path')
            dest.parent.mkdir(parents=True,exist_ok=True)
            with dest.open('xb') as f:f.write(z.read(PREFIX+name))
            check(digest(dest)==sha,'resource drift '+name)
    for name in ['libvulkan.1.dylib','libvulkan.dylib']:
        with (rt/'nvmtl'/name).open('xb') as out, (rt/LOADER).open('rb') as src:shutil.copyfileobj(src,out)
    meta=plistlib.loads(local(rt,'NVMTLDriver.bundle/Contents/Info.plist').read_bytes())
    check((meta['CFBundleExecutable'],meta['CFBundlePackageType'])==('NVMTLDriver','BNDL'),'plugin info')
    translator=local(rt,XLATE)
    lookups=set(re.findall(r'dlsym\(h,\s*"(nvmtl_\w+)"',source.read_text(encoding='utf8')))
    exports=set(output('llvm-nm','-gjU',translator).splitlines())
    check(len(lookups)==16 and all('_'+n in exports for n in lookups),'translator API')
    return dict(archive=LOCK['archive'],translator=digest(translator),lookups=len(lookups))
def precompile(src,tmp,rt):
    result=compile_msl(src,tmp)
    check(result['library']==LIBRARY,'different Apple library. Check toolchain before use.')
    with (rt/'probe.metallib').open('xb') as f:f.write((tmp/'probe.metallib').read_bytes())
    check(digest(rt/'probe.metallib')==LIBRARY,'copy failed')
    return {k:v for k,v in result.items() if k!='air'}
