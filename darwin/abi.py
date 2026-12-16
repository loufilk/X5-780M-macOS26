"""Compile both sides of the shared Phoenix ABI and check legacy display refusals."""
import json,os,re,sys,subprocess
from pathlib import Path
from source import check
from icd import output,EXPORTS
def refusals(driver):
    names=sorted(n for n in EXPORTS if n.startswith(('_radv_darwin_n48n_','_radv_darwin_scanout_')))
    check(len(names)==8,'legacy ABI')
    dis=output('llvm-objdump','-d','--no-show-raw-insn','--disassemble-symbols='+','.join(names),driver)
    bodies=dict(re.findall(r'<(_radv_darwin_\w+)>:\n(.*?)(?:\n\n|\Z)',dis,re.S))
    for name in names:
        ops=[s.split(':',1)[-1].split('#')[0].strip().split() for s in bodies[name].splitlines()]
        # Padding following retq may disassemble as unrelated data.
        check([s[0] for s in ops[:5] if s]==['pushq','movq','movl','popq','retq'],'unexpected legacy code '+name)
        # -ENOSYS is -78 on the Darwin SDK. Verify the immediate and destination.
        check(ops[2] in (['movl','$0xffffffb2,','%eax'],['movl','$-78,','%eax']),'unexpected return '+name)
    return len(names)
def abi(base,work,sdk):
    kernel=base/'src/phxbringup/PhxNativeABI.h'
    topology=base/'src/amd/phx_topology.h'
    mesa=work/'mesa'
    code=['#include <stdint.h>','#include <stddef.h>','#include "PhxNativeABI.h"',
          '#include "navi48_native_abi.h"','#undef PHX_TOPOLOGY_H',
          'constexpr unsigned kSelector=PHX_SEL_TOPOLOGY, kFlags=PHX_TOPOLOGY_RUNTIME_READY;',
          '#undef PHX_SEL_TOPOLOGY','#undef PHX_TOPOLOGY_VERSION','#undef PHX_TOPOLOGY_CAPTURED',
          '#undef PHX_TOPOLOGY_RUNTIME_READY','namespace client {','#include "phx_topology.h"','}',
          'static_assert(kSelector==PHX_SEL_TOPOLOGY && kSelector==PHXN_SEL_TOPOLOGY && kFlags==PHX_TOPOLOGY_RUNTIME_READY);',
          'static_assert(PHXN_SEL_SURF_GPU_MARK==22 && N48N_SEL_SCANX_ACQUIRE==22);',
          'static_assert(PHXN_ABI_MINOR>=12 && PHXN_VMID==8 && PHXN_SEL_BOIMPORTHOST==N48N_SEL_BO_IMPORT_HOST);']
    for field in ('UC_TYPE ABI_VERSION MAX_IBS MAX_BOS MAX_CTX FENCE_SLOTS SEL_HELLO SEL_QUERYINFO SEL_READREGS '
                  'SEL_BOCREATE SEL_BOFREE SEL_GEMVA SEL_CTX SEL_SUBMIT SEL_WAITSEQ').split():
        code.append(f'static_assert(unsigned(PHXN_{field})==unsigned(N48N_{field}));')
    total=0
    for key in ('gem_create_in','gem_va','ctx','cs_ib','cs_in','info','topology'):
        a,b,src=('phx_topology','client::phx_topology',topology) if key=='topology' else ('phxn_'+key,'n48n_'+key,kernel)
        text=re.sub(r'/\*.*?\*/|//[^\n]*','',src.read_text(encoding='utf8'),flags=re.S)
        body=re.search(r'struct\s+'+a+r'\s*\{([^{}]+)\}',text)[1]
        fields=re.findall(r'\b[a-zA-Z_]\w*',re.sub(r'\b(?:u?int(?:32|64)_t)\b','',body))
        check(fields,'empty struct')
        code.append(f'static_assert(sizeof({a})==sizeof({b}) && alignof({a})==alignof({b}));')
        for f in fields:
            code.append(f'static_assert(offsetof({a},{f})==offsetof({b},{f}) && __is_same(decltype({a}::{f}),decltype({b}::{f})));')
        total+=len(fields)
    subprocess.run([os.environ.get('CXX','clang++'),'-x','c++','-std=c++17','-target','x86_64-apple-macos26.0',
                    '-isysroot',sdk,'-Werror','-fsyntax-only','-I'+str(kernel.parent),'-I'+str(mesa/'include/darwin'),
                    '-I'+str(mesa/'src/amd/common/darwin'),'-'],input='\n'.join(code)+'\n',text=True,check=True,timeout=90)
    return dict(shared_structs=7,fields=total,legacy_refusals=refusals(work/'b/src/amd/vulkan/libvulkan_radeon.dylib'))
if __name__=='__main__':print(json.dumps(abi(*(Path(x).resolve() for x in sys.argv[1:]))))
