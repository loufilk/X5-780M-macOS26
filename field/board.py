"""Read-only Windows topology audit. No disk/firmware access, no serials in output."""
import json
import subprocess
import os

# Match instance *prefixes* and firmware location components. Never export instance paths.
DEVICES={
    'gpu':(r'PCI\VEN_1002&DEV_1900&SUBSYS_50081D05','GP17.VGA_'),
    'wlan':(r'PCI\VEN_14C3&DEV_7922','GPP6.WLAN'),
    'codec':(r'HDAUDIO\FUNC_01&VEN_14F1&DEV_1F87&SUBSYS_1D053040',''),
    'touchpad':(r'ACPI\UNIW0001','I2CB.TPAD'),
    'bluetooth':(r'USB\VID_13D3&PID_3585'+'\\','GP17.XHC0.RHUB.PRT5'),
    'camera':(r'USB\VID_04F2&PID_B7DD'+'\\','GP17.XHC1.RHUB.PRT1'),
    'camera0':(r'USB\VID_04F2&PID_B7DD&MI_00','GP17.XHC1.RHUB.PRT1.CAM0'),
    'camera1':(r'USB\VID_04F2&PID_B7DD&MI_02','GP17.XHC1.RHUB.PRT1.CAM1'),
    'lcd':(r'DISPLAY\BOE0D6C','GP17.VGA_.LCD_')
}
for dev,port in [('15B9','GP17.XHC0'),('15BA','GP17.XHC1'),('15C0','GP19.XHC3'),('15C1','GP19.XHC4')]:
    DEVICES[dev]=('PCI\\VEN_1022&DEV_'+dev+'&SUBSYS_50081D05',port)


def collect():
    if os.name!='nt':
        raise OSError('Windows required')
    source=r"""
$ErrorActionPreference='Stop'
$all=Get-PnpDevice -PresentOnly
$summary=[ordered]@{}
$edid=@()
foreach($spec in (ConvertFrom-Json -InputObject '@TABLE@')){
    $prefix=$spec.prefix
    $paths=$spec.path
    $rows=@($all | Where-Object {$_.InstanceId.StartsWith($prefix,[StringComparison]::OrdinalIgnoreCase)})
    $match=$false
    if($rows.Count -eq 1){
        $dev=$rows[0]
        $match=$dev.Status -eq 'OK'
        if($match -and $paths){
            $location=(Get-PnpDeviceProperty -InstanceId $dev.InstanceId -KeyName DEVPKEY_Device_LocationPaths).Data
            $match=@($location | Where-Object {$_.EndsWith($paths,[StringComparison]::OrdinalIgnoreCase)}).Count -eq 1
        }
        if($match -and $spec.name -eq 'lcd'){
            $reg='HKLM:\SYSTEM\CurrentControlSet\Enum\'+$dev.InstanceId+'\Device Parameters'
            $edid=@((Get-ItemProperty -LiteralPath $reg -Name EDID).EDID)
        }
    }
    $summary[$spec.name]=$match
}
$summary['keyboard_present']=@($all|Where-Object {$_.Class -eq 'Keyboard' -and $_.Status -eq 'OK'}).Count -gt 0
@{matches=$summary;edid=$edid} | ConvertTo-Json -Depth 5 -Compress
"""
    table=[dict(name=k,prefix=v,path='#'.join('ACPI('+x+')' for x in path.split('.') if x))
           for k,(v,path) in DEVICES.items()]
    result=subprocess.run(['powershell.exe','-NoProfile','-NonInteractive','-Command',
                           source.replace('@TABLE@',json.dumps(table))],capture_output=True,timeout=90)
    if result.returncode:
        raise RuntimeError('Windows PnP query failed')
    return json.loads(result.stdout)


def timings(edid):
    if (len(edid)!=256 or edid[:8]!=bytes.fromhex('00ffffffffffff00') or edid[126]!=1 or
        sum(edid[:128])%256 or sum(edid[128:])%256):
        raise ValueError('unexpected EDID or checksum')
    modes=[]
    for start in range(54,126,18):
        d=edid[start:start+18]
        clk=int.from_bytes(d[:2],'little')*10000
        if not clk:
            continue
        x,y=d[2]+((d[4]&240)<<4),d[5]+((d[7]&240)<<4)
        h=x+d[3]+((d[4]&15)<<8)
        v=y+d[6]+((d[7]&15)<<8)
        if not x or not y or h<=x or v<=y or d[17]&128:
            raise ValueError('invalid or interlaced panel timing')
        modes.append(dict(width=x,height=y,pixel_hz=clk,htotal=h,vtotal=v,hz=round(clk/(h*v),4)))
    extension=edid[128:]
    end=5+extension[2]
    if extension[:2]!=bytes([0x70,0x20]) or end>=127 or sum(extension[1:end+1])%256:
        raise ValueError('unexpected DisplayID section')
    ranges=[]
    pos=5
    while pos<end and any(extension[pos:end]):
        tag,rev,size=extension[pos:pos+3]
        pos+=3
        if pos+size>end:
            raise ValueError('truncated DisplayID block')
        if tag==0x2b:
            if rev!=0 or not size or size%6:
                raise ValueError('unsupported adaptive timing block')
            for i in range(pos,pos+size,6):
                d=extension[i:i+6]
                lo,hi=d[2],1+d[3]+((d[4]&3)<<8)
                if not 0<lo<=hi:
                    raise ValueError('invalid range')
                ranges.append([lo,hi])
        pos+=size
    expected={(2560,1600,2720,1700,60),(2560,1600,2720,1700,120)}
    seen={(d['width'],d['height'],d['htotal'],d['vtotal'],d['hz']) for d in modes}
    return dict(modes=modes,displayid_ranges=ranges,fixed_modes_present=expected<=seen)


def main():
    data=collect()
    raw=bytes(data.pop('edid'))
    report=timings(raw)
    for i in range(len(raw)):
        damaged=bytearray(raw)
        damaged[i]^=1
        try:
            timings(bytes(damaged))
        except ValueError:
            continue
        raise AssertionError('EDID mutation accepted')
    print(json.dumps(dict(source='Windows PnP',macos_executed=False,
                          matches=data['matches'],panel=report,checksum_negatives=len(raw)),indent=2))
    return 0 if report['fixed_modes_present'] and all(data['matches'].values()) else 2


if __name__=='__main__':
    raise SystemExit(main())
