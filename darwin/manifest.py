"""Normalize an x86_64 RADV manifest for a self-contained staging directory."""
from pathlib import Path
import json
from source import check
LIB='libvulkan_radeon.dylib'
def manifest(template):
    obj=json.loads(template.read_text(encoding='utf8'))
    api=obj['ICD']
    check(obj['file_format_version']=='1.0.1' and api['api_version']=='1.4.363','unsupported Vulkan manifest')
    check(api['library_arch']=='64' and Path(api['library_path']).name==LIB,'wrong library target')
    return {'file_format_version':'1.0.1','ICD':{'api_version':api['api_version'],'library_arch':'64','library_path':'./'+LIB}}
def validate(directory):
    src=directory/'radeon_icd.json'
    check(json.loads(src.read_text())==manifest(src),'ICD path is not package relative')
    file=directory/LIB
    check(file.is_file() and file.resolve().parent==directory.resolve(),'missing or external library')
    return file
