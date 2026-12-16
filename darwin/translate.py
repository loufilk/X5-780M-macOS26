"""Validate one specific AIR to SPIR-V translation before executing the Windows reference."""
from air import compile_msl
from source import check,digest
import json,subprocess,os,re,shutil
from pathlib import Path

# Deliberately narrow. Review changes offline before accepting another translation.
STAGES={
    'vert':('Vertex','2e4fabc8090a734be8f1ea4ccbc99f13095c8f763d16ceb80da94fed08e9d3dc'),
    'frag':('Fragment','12cc5cf67d43ba70b770224d1367ea462e712151a2744eef2dc11ab9f8a12a54'),
    'comp':('GLCompute','5d1d3f9f573aa9def012fcef35a1abe55938c31815a3a37ce572bd830ed8073c')
}
def layout(r,c):
    check(r['profile']==c['profile'] and r['kind']=='render' and c['kind']=='compute','profile')
    for obj,stages in ((r,['vert','frag']),(c,['comp'])):
        check([s['stage'] for s in obj['stages']]==stages,'stage order')
        for s in obj['stages']:
            check(s['entry_point']=='main' and not s['stage_flags'] and s['required_subgroup_size'] is None,'entry')
    check(r['layout']==dict(sets=[dict(set=0,bindings=[],flags=0)],push_constants=[]) and not r['interface']['slots'],'render resources')
    check(r['graphics']['color_attachments']==[dict(format=44,write_mask=15,blend=None)] and r['graphics']['topology']==3,'color')
    slot=dict(stage='Kernel',index=0,**{'class':'Buffer'})
    bind=dict(binding=0,ty=7,count=1,stages=32,source=dict(Buffer=slot),flags=0,variables=1)
    check(c['layout']==dict(sets=[dict(set=0,bindings=[bind],flags=0)],push_constants=[dict(stages=32,offset=0,size=64)]),'kernel resources')
    check(c['interface']['push']==[dict(stage='Kernel',argument_table_size=0,tail_word=60,push_range=[0,64],fields=[
        dict(field='DispatchRegion',loc=dict(Push=dict(offset=0)),size=32),
        dict(field=dict(SlotBindOffset=slot),loc=dict(Push=dict(offset=32)),size=4)])],'dispatch ABI')
    keys=[dict(LocalSize=d) for d in 'XYZ']+['MultiRegion','DeepThreadgroup']+[dict(WorkgroupSize=d) for d in 'XYZ']
    check(c['stages'][0]['specialization']['constants']==[
        dict(id=i,key=k,size=4,default=int(isinstance(k,dict))) for i,k in enumerate(keys)],'specialization')
    check(c['metal_info']['thread_execution_width']==32,'logical SIMD width')
def logical(text,model):
    check(re.findall(r'OpCapability\s+(\w+)',text)==['Shader'],'unexpected capability')
    check('OpMemoryModel Logical GLSL450' in text and 'OpConvertUToPtr' not in text and 'PhysicalStorage' not in text,'address model')
    check(re.findall(r'OpEntryPoint\s+(\w+)\s+%\w+\s+"([^"]*)"',text)==[(model,'main')],'stage mismatch')
def translate(src,work):
    proof=compile_msl(src,work)
    env=dict(os.environ,TMPDIR=str(work),TMP=str(work),TEMP=str(work))
    def run(*args):
        return subprocess.run([shutil.which(args[0]),*args[1:]],check=True,env=env,cwd=work,text=True,stdout=subprocess.PIPE,timeout=90).stdout
    def read(f):return json.loads((work/f).read_text(encoding='utf8'))
    run('vulkaninfo','--json=0','-o','gpu.json')
    dev=read('gpu.json')['capabilities']['device']['properties']['VkPhysicalDeviceProperties']
    check((dev['vendorID'],dev['deviceID'])==(0x1002,0x1900),'requires Phoenix as device zero')
    for output,params in [('render',['x5v','--fragment','x5f','--color-format','0:BGRA8Unorm']),('comp',['x5c'])]:
        run('metal2vulkan','probe.metallib',output+'.spv','--profile','gpu.json','--function',*params,'--emit-meta',output+'.json')
    layout(read('render.json'),read('comp.json'))
    for stage,(model,expected) in STAGES.items():
        file=work/(stage+'.spv')
        if stage!='comp':(work/('render.'+file.name)).rename(file)
        run('spirv-val','--target-env','vulkan1.3',file)
        logical(run('spirv-dis',file),model)
        proof[stage]=digest(file)
        check(proof[stage]==expected,'unreviewed '+stage+' module '+proof[stage])
    return proof
