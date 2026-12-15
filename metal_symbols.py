"""Audit emitted Objective-C implementations before the linker strips names."""
from collections import Counter
import re,sys,subprocess
def inspect(text):
    methods=Counter(re.findall(r' [tT] ([-+])\[(\w+)(?:\(\w+\))? ([^\]]+)\]',text))
    dup=[cls+'.'+name for (_,cls,name),n in methods.items() if n>1]
    if dup: raise ValueError('duplicate Objective-C implementation '+', '.join(dup))
    expected={'NVMTLDevice':['registryID','newBufferWithBytesNoCopy:length:options:deallocator:',
              'minimumTextureBufferAlignmentForPixelFormat:','queryTimestampFrequency'],
              'NVMTLRenderCommandEncoder':['setMeshBuffers:offsets:withRange:'],
              'NVMTLComputePipelineState':['functionHandleWithName:'],
              'NVMTLCommandBuffer':['nvmtlSubmitWithEvents','nvmtlFinishCallbacks']}
    for cls,names in expected.items():
        for name in names:
            if ('-',cls,name) not in methods: raise ValueError('missing '+cls+'.'+name)
    paired=0
    for mode,cls,name in methods:
        if name.startswith('newX5'):public='new'+name[5:]
        elif name.startswith('x5_') and not name.startswith('x5_handleNamed:'):public=name[3:]
        else:continue
        if (mode,cls,public) not in methods:raise ValueError('missing '+cls+'.'+public)
        paired+=1
    if paired<45:raise ValueError('incomplete Metal bridge set')
    return dict(methods=len(methods),duplicates=0,bridges=paired)
if __name__=='__main__':
    print(inspect(subprocess.check_output(['llvm-nm',sys.argv[1]],text=True)))
