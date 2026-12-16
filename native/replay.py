"""Exercise selected patched kernel methods against memory-only stand-ins.
No IOKit, PCI discovery, device loading or privileged access.
"""
from pathlib import Path
import json,os,sys,re,tempfile,subprocess
HERE=Path(__file__).resolve().parent
ROOT=HERE.parent
sys.path.insert(0,str(ROOT))
from apply26 import patch_data,check,digest
from firmware import slices
PORT=['clearRing','pspWaitTos','pspRing','pspRunCmd','pspSubmit','fwStage','loadIpFw','pspCtl','pspRaw','smuPoll','smuMessage']

PORT+=['killWaves','hangCheck','rawFence', 'queueFence', 'adoptQueue']

PORT+=['ringPut', 'gpuSubmit', 'gpuRetired', 'gpuRetiredLocked']

PORT+=['sampleIdle','mesState','mesUpload','bootSession','vramRead']
PORT+=['ptTable','ptTablePhys','vmPte','vmFlushTlb','vmidAlloc','vmBind','vmidFree','vmMap','vmUnmap']
PORT+=['setPowerState','beginAccess','endAccess','readRegs','writeReg','doorbellWrite']
CLIENT_SETUP=['doReadRegs','doDbgWriteReg','doDbgDoorbell','doDbgAdoptQueue']
CLIENT=CLIENT_SETUP+['externalMethod','dispatchMethod','clientMemoryForType','doBoImportHost','doBoFree','doBoCreate','boRelease','doCtx','doIdleSample','doX5Binding','doX5Progress','ibCovered','doSubmit','retireFences','doWaitSeq','doGemVa','waitIdle']
def method(text,key,owner="PhxBringup"):
    pattern=r'^(?:IOReturn|void|bool|uint32_t|uint64_t|uint64_t \*) ?'+owner+'::'+key+r'\([^;{]*?\)(?: const)? \{.*?^\}'
    matches=re.findall(pattern,text,re.M|re.S)
    check(len(matches)==1,'kernel method '+key)
    return matches[0]

def prepare(base,tmp):
    for rel,pin in json.loads((HERE/'replay.json').read_text()).items():
        data=(base/rel).read_bytes().replace(b'\r\n',b'\n')
        check(digest(data)==pin,'unexpected '+rel)
        out=tmp/rel
        out.parent.mkdir(parents=True,exist_ok=True)
        out.write_bytes(data)
    source=base/'src/phxbringup/PhxBringup.cpp'
    text=patch_data('gpu',source.name,source.read_bytes()).decode()
    check("PhxIB " not in method(text,"doSubmit","IOAccelPhxNativeClient"), "raw command logging")
    first=text.index('    static constexpr uint32_t kPtChunkBytes')
    last=text.index('    uint64_t *ptTable(',first)
    fields=text[first:last].replace('    uint32_t vmBind(uint32_t handle);','')
    (tmp/'VmFields.inc').write_text(fields,encoding='utf8',newline='\n')
    begin=text.index('static constexpr uint32_t kFirstUserVmid')
    end=text.index('static inline void flushLine',begin)
    regs=re.findall(r"^static constexpr uint32_t kRegSqCmd = .*?;",text,re.M)
    check(len(regs)==1,"watchdog constants")
    (tmp/'VmConstants.inc').write_text(regs[0]+'\n'+text[begin:end],encoding='utf8',newline='\n')
    sleeper = re.findall(r"^static bool x5Wait\([^;{]*?\) \{.*?^\}",text,re.M|re.S)
    check(len(sleeper)==1,"shared wait function")
    (tmp/"Wait.inc").write_text(sleeper[0]+"\n")
    methods=[method(text,key) for key in PORT]
    frame=re.search(r'^struct PhxGfxRbFrame \{.*?^static_assert\(sizeof\(PhxGfxRbFrame\).*?;',text,re.M|re.S)
    check(frame,'missing PSP frame')
    (tmp/'Frame.inc').write_text(frame[0]+'\n')
    (tmp/'Port.inc').write_text('\n'.join(methods)+'\n',encoding='utf8',newline='\n')
    decls=[body[:body.index('{')].replace('PhxBringup::','').strip()+';' for body in methods]
    (tmp/'Decls.inc').write_text('\n'.join(decls)+'\n')
    constants=text[text.index('static x5::Memory x5Memory'):text.index('static constexpr uint64_t kVaMask')]
    (tmp/'BoConstants.inc').write_text(constants)
    fields=text[text.index('    x5::Slots<PHXN_MAX_BOS> liveBos;'):text.index('    struct Map {',text.index('    x5::Slots<PHXN_MAX_BOS> liveBos;'))]
    (tmp/'BoFields.inc').write_text(fields)
    guard=text[text.index('    bool x5ControlReady('):text.index('    x5::MesOwner x5Mes;')]
    access=guard+text[text.index('    bool x5VideoReg('):text.index('    IOReturn mesUpload(')]
    check('x5SetupWrite' in access,'missing guarded setup write')
    (tmp/'SetupAccess.inc').write_text(access)
    golden=re.findall(r'^static constexpr uint64_t kGoldenTscUpper = .*?;',text,re.M)
    check(len(golden)==1,'timestamp register')
    client=golden+[method(text,key,'IOAccelPhxNativeClient') for key in CLIENT]
    find=re.findall(r'^IOAccelPhxNativeClient::Bo \*IOAccelPhxNativeClient::findBo\([^;{]*\) \{.*?^\}',text,re.M|re.S)
    check(len(find)==1,"buffer handle lookup")
    client.append(find[0].replace("::findBo(","::findOwned("))
    (tmp/'Client.inc').write_text('\n'.join(client)+'\n',encoding='utf8',newline='\n')
    helpers=[re.findall(r'^static bool '+key+r'\([^;{]*?\) \{.*?^\}',text,re.M|re.S)
             for key in ['vaCanonical','shape']]
    check(all(len(x)==1 for x in helpers),'missing client helper')
    (tmp/'ClientFunctions.inc').write_text('\n'.join(x[0] for x in helpers)+'\n')
    selectors = ["doDbgVramRead", "doBootSession", "doHello", "doX5Layout", "doDbgSmu", "doDbgPspRaw", "doDbgPspCtl",
                 "doDbgPspRing", "doDbgFwStage", "doDbgLoadIpFw"]
    bodies = [method(text, name, "IOAccelPhxNativeClient") for name in selectors]
    version = re.findall(r"^#define PHX_KEXT_BUILD \d+u",text,re.M)
    check(len(version)==1,"kext build identifier")
    (tmp/"BootSelectors.inc").write_text("\n".join(version+bodies)+"\n",encoding="utf8",newline="\n")
    (tmp/"BootDecls.inc").write_text("".join("IOReturn "+s+"(IOExternalMethodArguments *);\n" for s in selectors))
    return text

def run(base,archive):
    output=ROOT/'build';output.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=output) as name:
        tmp=Path(name)
        prepare(base,tmp)
        env=dict(os.environ,TMPDIR=name,TEMP=name,TMP=name,ASAN_OPTIONS='detect_leaks=0',UBSAN_OPTIONS='halt_on_error=1')
        exe=tmp/('replay.exe' if os.name=='nt' else 'replay')
        flags=['-std=c++17','-O1','-Wall','-Wextra','-Werror','-pthread','-fno-omit-frame-pointer',
               '-I'+name,'-I'+str(ROOT),'-I'+str(tmp/'src'),'-I'+str(tmp/'src/phxbringup')]
        if os.environ.get('X5_SANITIZE')=='1':flags+=['-fsanitize=address,undefined','-fno-sanitize-recover=all']
        subprocess.run([env.get('CXX','clang++'),*flags,HERE/'replay.cpp','-o',exe],env=env,cwd=tmp,check=True,timeout=90)
        payload=b''.join(data for _,_,data in slices(archive))
        subprocess.run([exe],input=payload,env=env,cwd=tmp,timeout=90,check=True)
        print('Patched methods',len(PORT)+len(CLIENT),'hardware writes 0')
if __name__=='__main__':run(*(Path(a).resolve() for a in sys.argv[1:]))
