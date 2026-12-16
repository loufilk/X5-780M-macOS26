"""Exercise offline kernel artifacts and rejected metadata. No driver execution."""
import argparse
import json
from pathlib import Path
import plistlib
import struct
from kernel import NAMES, PINS, UNITS, check, digest, local, narrow
from kernel_image import inspect
from kernel_imports import resolve


def tests(base, folder):
    report = json.loads(local(folder, 'kernel-report.json'))
    check(report['loaded'] is False and report['kernel_execution'] is False and
          report['signed'] is False and report['target'] == 'X5HP4NAG' and
          report['arch'] == 'x86_64', 'wrong report')
    objects = {mod+'-'+Path(unit).stem+'.o' for mod, units in UNITS.items() for unit in units}
    check(set(report['objects']) == objects, 'incomplete object set')
    for name in objects:
        check(digest(local(folder, name, True)) == report['objects'][name], 'object drift')
    rejected = 0

    def bad(fn, *args):
        nonlocal rejected
        try:
            fn(*args)
        except (ValueError, struct.error):
            rejected += 1
        else:
            raise AssertionError('corrupt input accepted')

    def replace(data, pos, word):
        return data[:pos] + struct.pack('<I', word) + data[pos+4:]

    def u32(data, pos):
        return struct.unpack_from('<I', data, pos)[0]

    for mod, name in NAMES.items():
        original = local(base, 'src/'+mod+'/Info.plist')
        info = local(folder, name+'.plist', True)
        check(narrow(mod, original) == info, 'unexpected matcher')
        for item in plistlib.loads(info)['IOKitPersonalities'].values():
            check(item['IOPCIPrimaryMatch'] == '0x19001002' and item['IOPCISecondaryMatch'] == '0x50081d05'
                  and 'IOPCIMatch' not in item, 'PCI scope')
        for field, value in [('IOPCIMatch', '0x15bf1002'), ('IOClass', 'other'),
                             ('IOProviderClass', 'other'), ('IOPCISecondaryMatch', '0xffffff')]:
            changed = plistlib.loads(original)
            next(iter(changed['IOKitPersonalities'].values()))[field] = value
            bad(narrow, mod, plistlib.dumps(changed))
        bad(narrow, mod, info)
        if not report['modules']:
            continue
        data = local(folder, name+'.macho', True)
        actual, names = inspect(data, info)
        check(actual == report['modules'][name] and len(names) == actual['imports'] and
              actual['import_list_sha256'] == PINS['imports'][mod], 'kernel report drift')
        if report['recovery']:
            check(report['recovery']['modules'][name]['linked'] == len(names), 'incomplete resolution')
        for key in ('CFBundlePackageType', 'CFBundleIdentifier', 'CFBundleVersion'):
            changed = plistlib.loads(info)
            changed[key] = 'mismatch'
            bad(inspect, data, plistlib.dumps(changed))
        for pos, word in ((0, 0), (4, 0x0100000c), (12, 2), (16, 0), (16, 129), (20, 1),
                          (32, 12), (36, 0), (36, 12), (32+60, 7), (32+64, 0xffffffff)):
            bad(inspect, replace(data, pos, word), info)
        for length in (0, 31, 40, len(data)//2):
            bad(inspect, data[:length], info)
        offset = 32
        commands = {}
        segments = {}
        sections = {}
        for _ in range(u32(data, 16)):
            commands[u32(data, offset)] = offset
            if u32(data, offset) == 25:
                segment = data[offset+8:offset+24].split(b'\0')[0].decode('ascii')
                segments[segment] = offset
                for i in range(u32(data, offset+64)):
                    entry = offset + 72 + i*80
                    section = data[entry:entry+16].split(b'\0')[0].decode('ascii')
                    sections[segment, section] = entry
            offset += u32(data, offset+4)
        syms = commands[2]+8
        dyn = commands[11]+8
        for pos in (syms, syms+8, u32(data, syms), dyn, dyn+8, dyn+16):
            bad(inspect, replace(data, pos, 0xffffffff), info)
        text = segments['__TEXT']
        writable = segments['__DATA']
        links = segments['__LINKEDIT']
        instructions = sections['__TEXT', '__text']
        zero = sections['__DATA', '__bss']
        initializer = sections['__DATA', '__mod_init_func']
        init_addr = u32(data, initializer+32)
        init_file = u32(data, initializer+48)
        first_import = u32(data, syms) + 16*u32(data, dyn+16)
        # These corruptions preserve file size. In particular, changing only vmsize
        # leaves the file mappings intact but would overlap a segment after loading.
        for pos, value in ((text+32, u32(data, text+32)+1),
                           (writable+32, u32(data, writable+32)+1),
                           (links+40, u32(data, links+40)-1),
                           (links+24, u32(data, links+24)-1),
                           (instructions+48, u32(data, instructions+48)+16),
                           (instructions+52, 64), (instructions+56, 8), (instructions+60, 1),
                           (instructions+64, 1), (zero+48, 1), (zero+64, 0),
                           (initializer+64, 10), (initializer+40, 0), (init_file, 1),
                           (first_import+4, 0x101), (first_import+8, 1),
                           (syms, 32), (syms+8, u32(data, syms)), (dyn+24, 1)):
            bad(inspect, replace(data, pos, value), info)
        local_start = u32(data, dyn+64)
        local_count = u32(data, dyn+68)
        init_reloc = next(i for i in range(local_start, local_start+8*local_count, 8)
                          if u32(data, i) == init_addr)
        bad(inspect, replace(data, init_reloc+4, (u32(data, init_reloc+4) & 0xff000000) | 2), info)
        # Drop the required record by replacing it with the tail and shrinking the table.
        moved = bytearray(data)
        tail = local_start + (local_count-1)*8
        moved[init_reloc:init_reloc+8] = data[tail:tail+8]
        bad(inspect, replace(bytes(moved), dyn+68, local_count-1), info)
        for index in (14, 16):
            field = dyn+index*4
            start = u32(data, field)
            check(u32(data, field+4) >= 2, 'too few relocations')
            bits = u32(data, start+4)
            for pos, value in ((field+4, 0), (field, len(data)), (start, 0xffffffff),
                               (start+4, bits & 0xff000000), (start+4, bits ^ (1 << 27)),
                               (start+4, bits ^ (1 << 30)), (start+8, u32(data, start))):
                bad(inspect, replace(data, pos, value), info)
    bad(resolve, '_missing', {}, {})
    bad(resolve, '_hidden', {}, {'_hidden': {'com.apple.kernel'}})
    bad(resolve, '_other', {'com.apple.kpi.libkern'}, {'_other': {'com.apple.iokit.IOPCIFamily'}})
    print('Kernel objects', len(objects), 'linked images', len(report['modules']),
          'rejected', rejected, 'invalid inputs, zero loads')


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('base', type=Path)
    parser.add_argument('folder', type=Path)
    args = parser.parse_args()
    tests(args.base.resolve(strict=True), args.folder.resolve(strict=True))
