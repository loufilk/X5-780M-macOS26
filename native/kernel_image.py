"""Inspect unbundled x86_64 Darwin kernel link results. Never load an image."""
import plistlib, hashlib, struct


def demand(ok, reason):
    if not ok:
        raise ValueError(reason)


def digest(b):
    return hashlib.sha256(b).hexdigest()


def cut(b, i, n):
    demand(0 <= i <= len(b) and 0 <= n <= len(b) - i, 'bad offset')
    return b[i:i + n]


def cstr(b, i):
    return b[i:b.index(b'\x00', i)].decode('utf8')


def commands(b):
    magic, cpu, sub, typ, n, sz, flags, r = struct.unpack_from('<8I', b)
    demand((magic, cpu, typ) == (0xfeedfacf, 0x01000007, 11) and 0 < n <= 128 and sz <= len(b) - 32, 'not x86_64 MH_KEXT_BUNDLE')
    i = 32
    for j in range(n):
        cmd, size = struct.unpack_from('<II', b, i)
        demand(size >= 8 and size % 8 == 0 and i + size <= 32 + sz, 'bad load command')
        yield (cmd, cut(b, i, size))
        i += size
    demand(i == 32 + sz, 'Mach-O load command size')


def inspect(b, info):
    pl = plistlib.loads(info)
    demand(pl['CFBundlePackageType'] == 'KEXT', 'unexpected package type')
    segs = []
    ranges, segments, payload = [], {}, []
    link_tables = []
    singletons = set()
    header_end = 32 + struct.unpack_from('<I', b, 20)[0]

    def reserve(items, start, size):
        end = start + size
        demand(size > 0 and end <= 1 << 64 and all(end <= lo or start >= hi for lo, hi in items),
               'empty, overlapping or overflowing range')
        items.append((start, end))

    sections = {}
    table = dyn = None
    spans = []
    layout = []
    section_count = 0
    names_seen = set()
    for cmd, c in commands(b):
        # SEGMENT_64, SYMTAB, DYSYMTAB, UUID, SOURCE_VERSION or BUILD_VERSION.
        demand(cmd in (0x19, 2, 11, 0x1b, 0x2a, 0x32), 'unexpected kernel load command')
        if cmd != 0x19:
            demand(cmd not in singletons, 'duplicate command')
            singletons.add(cmd)
            if cmd == 0x32:
                demand(len(c) >= 24 and len(c) == 24+8*struct.unpack_from('<I', c, 20)[0],
                       'build command size')
            else:
                demand(len(c) == {2: 24, 11: 80, 0x1b: 24, 0x2a: 16}[cmd], 'command size')
        if cmd == 25:
            va, mem, fileoff, fs, maxp, access, ns, fl = struct.unpack_from('<QQQQIIII', c, 24)
            cut(b, fileoff, fs)
            segment = c[8:24].split(b'\x00')[0].decode('ascii')
            access_map = {'__TEXT': 5, '__DATA': 3, '__LINKEDIT': 1}
            demand(segment not in names_seen and access == maxp == access_map.get(segment), 'segment permissions')
            # Zero-fill space has a virtual range even if file-backed data ends earlier.
            reserve(ranges, va, mem)
            reserve(payload, fileoff, fs)
            segments[segment] = (fileoff, fileoff+fs)
            if segment == '__TEXT':
                demand(va == fileoff == 0 and header_end <= fs, 'header outside text')
            elif segment == '__LINKEDIT':
                demand(not ns, 'unexpected linkedit section')
            names_seen.add(segment)
            section_count += ns
            demand(fs <= mem and ns <= 512 and (len(c) == 72 + 80 * ns), 'segment extents')
            segs.append((va, fs, fileoff, access))
            for j in range(ns):
                raw, seg, addr, length = struct.unpack_from('<16s16sQQ', c, 72 + 80 * j)
                name = raw.split(b'\x00')[0].decode()
                demand(va <= addr and addr + length <= va + mem, 'section extents')
                demand(seg.split(b'\x00')[0].decode('ascii') == segment, 'section in wrong segment')
                offset, align, reloc, nreloc, flags = struct.unpack_from('<5I', c, 72 + 80*j + 48)
                section_type = flags & 255
                reserve(spans, addr, length)
                demand(align < 64 and not addr % (1 << align) and not reloc and not nreloc,
                       'section alignment or relocation')
                zero = section_type in (1, 12, 18)
                if zero:
                    demand(segment == '__DATA' and not offset, 'unexpected zero fill')
                else:
                    demand(offset == fileoff+addr-va and offset >= header_end and
                           offset+length <= fileoff+fs, 'section outside file mapping')
                layout.append((segment, name, addr, addr+length, zero))
                if name in ('__mod_init_func', '__mod_term_func'):
                    demand(section_type == (9 if name == '__mod_init_func' else 10), 'initializer type')
                    demand(name not in sections and segment == '__DATA', 'bad initializer section')
                    sections[name] = (addr, length)
        elif cmd == 2:
            table = struct.unpack_from('<4I', c, 8)
        elif cmd == 11:
            dyn = struct.unpack_from('<18I', c, 8)

    def location(addr, size):
        items = [fo + addr - va for va, n, fo, perm in segs if va <= addr and addr + size <= va + n]
        demand(len(items) == 1, 'missing file-backed resource')
        return items[0]
    demand(len(names_seen) == 3 and table and dyn and len(sections) == 2, 'missing linker data or C++ constructor/destructor')
    def link_data(offset, length):
        lo, hi = segments['__LINKEDIT']
        demand(lo <= offset and offset+length <= hi, 'table outside linkedit')
        reserve(link_tables, offset, length)
        return cut(b, offset, length)

    def section_at(addr, size):
        match = [(i, seg, name) for i, (seg, name, lo, hi, zero) in enumerate(layout, 1)
                 if not zero and lo <= addr and addr+size <= hi]
        demand(len(match) == 1, 'not within a file-backed section')
        return match[0]

    def code(addr):
        demand(section_at(addr, 1)[1:] == ('__TEXT', '__text'), 'not an instruction address')

    so, n, st, sz = table
    demand(not any(dyn[6:14]), 'unsupported auxiliary symbol tables')
    demand(not dyn[0] and dyn[2] == dyn[1] and dyn[2]+dyn[3] == dyn[4] and dyn[4]+dyn[5] == n,
           'symbol boundaries')
    names = link_data(st, sz)
    symbols = link_data(so, n * 16)
    defs = {}
    imports = []
    for i in range(n):
        ix, typ, sect, desc, val = struct.unpack_from('<IBBHQ', symbols, i * 16)
        demand(ix < sz, 'bad symbol name')
        name = cstr(names, ix)
        undefined = (typ & 0x0e) == 0 and (typ & 1) == 1
        demand(undefined == (i >= dyn[4]), 'misplaced import')
        if undefined:
            demand(typ == 1 and not sect and not val and desc == 0xfe00 and name.startswith('_'),
                   'expected dynamic undefined symbol')
            imports.append(name)
        elif name in ('_kmod_info', '__start', '__stop'):
            demand(name not in defs, 'duplicate module definition')
            demand(typ & 0x0e == 0x0e and section_at(val, 1)[0] == sect, 'misplaced module symbol')
            defs[name] = val
    demand(len(imports) == dyn[5] and dyn[4] + dyn[5] == n and (len(defs) == 3), 'invalid symbols')
    forbid = ('___cxa', '___dso_handle', '_atexit', '_malloc', '_free', '_dlopen', '_dlsym', '__Unwind', '__ZSt')
    demand(not [x for x in imports if any((x == f or (f in ('___cxa', '__Unwind', '__ZSt') and x.startswith(f)) for f in forbid))], 'userspace import')
    demand(len(set(imports)) == len(imports), 'duplicate import')
    kmod = defs['_kmod_info']
    demand(section_at(kmod, 196)[1:] == ('__DATA', '__data'), 'module metadata outside data')
    k = location(kmod, 196)
    demand(cstr(b, k + 16) == pl['CFBundleIdentifier'] and cstr(b, k + 80) == pl['CFBundleVersion'], 'kmod identity mismatch')
    demand(struct.unpack_from('<QQ', b, k + 180) == (defs['__start'], defs['__stop']), 'wrong kmod entry points')
    demand(defs['__start'] != defs['__stop'], 'aliased entry points')
    for name in ('__start', '__stop'):
        code(defs[name])
    required = {kmod+180, kmod+188}
    for addr, length in sections.values():
        demand(length and length % 8 == 0, 'empty init/term list')
        required.update(range(addr, addr+length, 8))
        for ptr, in struct.iter_unpack('<Q', cut(b, location(addr, length), length)):
            code(ptr)
    # This toolchain emits absolute pointers and PC-relative external branches.
    sites = set()
    for idx, external in ((14, 1), (16, 0)):
        off, count = dyn[idx:idx + 2]
        demand(count > 0, 'missing relocations')
        for address, bits in struct.iter_unpack('<II', link_data(off, count * 8)):
            symbol = bits & 0xffffff
            kind, width, relative = bits >> 28, (bits >> 25) & 3, (bits >> 24) & 1
            demand((bits >> 27) & 1 == external, 'wrong relocation table')
            demand(dyn[4] <= symbol < n if external else 1 <= symbol <= section_count, 'relocation index')
            demand((kind, width, relative) == (0, 3, 0) or
                   (external and (kind, width, relative) == (2, 2, 1)), 'relocation shape')
            _, segment, section = section_at(address, 1 << width)
            if kind == 2:
                demand((segment, section) == ('__TEXT', '__text'), 'branch outside code')
            else:
                demand(segment == '__DATA', 'pointer outside data')
            if not external and address in required:
                demand(layout[symbol-1][:2] == ('__TEXT', '__text'), 'entry relocation target')
                required.remove(address)
            span = range(address, address + (1 << width))
            demand(sites.isdisjoint(span), 'overlapping relocation')
            sites.update(span)
    demand(not required, 'missing entry relocation')
    report = {'sha256': digest(b), 'bundle': pl['CFBundleIdentifier'], 'imports': len(imports), 'external_relocations': dyn[15], 'local_relocations': dyn[17], 'format': 'MH_KEXT_BUNDLE'}
    imports.sort()
    report['import_list_sha256'] = digest(''.join((x + '\n' for x in imports)).encode('utf8'))
    report['personality_sha256'] = digest(info)
    return (report, imports)
