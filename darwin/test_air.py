"""Compile, translate and test refusal paths without submitting work. Reads a local Vulkan profile."""
from translate import translate,layout,logical
from source import check
from pathlib import Path
from copy import deepcopy
import os, subprocess
import json,tempfile
ROOT=Path(__file__).resolve().parents[1]
def test():
    base=ROOT/'build'
    base.mkdir(exist_ok=True)
    with tempfile.TemporaryDirectory(dir=base) as t:
        work=Path(t)
        translate(ROOT/'X5Devices.m',work)
        exe=work/('stages.exe' if os.name=='nt' else 'stages')
        args=['-std=c++17','-O1','-Wall','-Wextra','-Werror','-I'+str(ROOT)]
        if os.getenv('X5_SANITIZE')=='1':
            args+=['-fsanitize=address,undefined','-fno-sanitize-recover=all']
        subprocess.run([os.getenv('CXX','clang++'),*args,ROOT/'native/spirv_stage.cpp','-o',exe],cwd=work,check=True,timeout=90)
        subprocess.run([exe],cwd=work,check=True,timeout=60)
        inputs=[json.loads((work/name).read_text()) for name in ('render.json','comp.json')]
        mutations=[
            (0,['profile'],'other'),(0,['interface','slots'],[1]),(0,['layout','sets',0,'bindings'],[1]),
            (0,['graphics','color_attachments',0,'format'],37),(0,['stages',1,'stage_flags'],1),
            (1,['stages',0,'specialization','constants',5,'id'],6),
            (1,['stages',0,'specialization','constants',0,'default'],0),
            (1,['layout','sets',0,'bindings',0,'count'],2),(1,['layout','sets',0,'bindings',0,'binding'],1),
            (1,['layout','push_constants',0,'size'],32),(1,['interface','push',0,'fields',1,'size'],8),
            (1,['metal_info','thread_execution_width'],64)]
        for index,path,value in mutations:
            pair=deepcopy(inputs)
            target=pair[index]
            for key in path[:-1]:target=target[key]
            target[path[-1]]=value
            try:layout(*pair)
            except ValueError:continue
            raise AssertionError(path)
        text='OpCapability Shader\nOpMemoryModel Logical GLSL450\nOpEntryPoint Vertex %1 "main"\n'
        logical(text,'Vertex')
        for suffix in ('OpCapability Int64','OpConvertUToPtr','PhysicalStorage','OpEntryPoint Fragment %2 "main"'):
            try:logical(text+suffix,'Vertex')
            except ValueError:continue
            raise AssertionError(suffix)
        print('rejected',len(mutations)+4,'shader interface and addressing mutations')
if __name__=='__main__':test()
