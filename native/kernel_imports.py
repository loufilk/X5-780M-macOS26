"""Static x86_64 fileset checks using local Apple recovery KCs. No mounting, injection or kernel calls."""
import collections, hashlib, plistlib, re, struct
FILES = {'BootKernelExtensions.kc': 'c80161fa3065883753fc285339281361a8469cbb6fb27653c88e2a22eb4807a4', 'BaseSystemKernelExtensions.kc': '60d3f43f1a23847aa8b60b7c57153fd93d20d0653c116d14da4875f09e5d2f04'}


def check(ok, reason):
    if not ok:
        raise ValueError(reason)


def commands(b, o):
    magic, cpu, _, kind, n, sz = struct.unpack_from('<6I', b, o)
    check(magic == 0xfeedfacf and cpu == 0x01000007 and (o or kind == 12), 'x86_64 fileset')
    i = o + 32
    for _ in range(n):
        c, m = struct.unpack_from('<II', b, i)
        check(m >= 8 and i + m <= o + 32 + sz <= len(b), 'bad command')
        yield (c, b[i:i + m])
        i += m
    check(i == o + 32 + sz, 'load command extent')


def version(v):
    m = re.fullmatch('(\\d+)(?:\\.(\\d+))?(?:\\.(\\d+))?(?:(d|a|b|fc|f)(\\d+))?', v)
    check(m, 'unrecognized bundle version ' + v)
    a, b, c, stage, n = m.groups()
    return (int(a), int(b or 0), int(c or 0), {'d': 0, 'a': 1, 'b': 2, 'fc': 3, 'f': 3, None: 4}[stage], int(n or 0))


def index(folder):
    providers = collections.defaultdict(set)
    libs = {}
    pre = {}
    for filename, sha in FILES.items():
        b = (folder / filename).read_bytes()
        check(hashlib.sha256(b).hexdigest() == sha, 'unknown kernel collection ' + filename)
        for c, d in commands(b, 0):
            if c == 25 and d[8:22] == b'__PRELINK_INFO':
                start, size = struct.unpack_from('<QQ', d, 40)
                pl = plistlib.loads(b[start:start + size].split(b'\x00')[0])
                pre[filename] = pl
                libs.update({q['CFBundleIdentifier']: q for q in pl['_PrelinkInfoDictionary']})
            if c != 0x80000035:
                continue
            _, off, k = struct.unpack_from('<QQI', d, 8)
            name = d[k:d.index(b'\x00', k)].decode()
            cmds = dict(commands(b, off))
            if 2 not in cmds:
                continue
            pos, n, st, sz = struct.unpack_from('<4I', cmds[2], 8)
            lo, count = struct.unpack_from('<II', cmds[11], 16) if 11 in cmds else (0, n)
            check(lo + count <= n and pos + n * 16 <= len(b) and (st + sz <= len(b)), 'symbol bounds')
            for ix, typ, sect, desc, val in struct.iter_unpack('<IBBHQ', b[pos + lo * 16:pos + (lo + count) * 16]):
                if typ & 241 != 1 or not typ & 14:
                    continue
                check(ix < sz, 'string index')
                export = b[st + ix:b.index(b'\x00', st + ix, st + sz)].decode('utf8', 'replace')
                providers[export].add(name)
    check(pre['BootKernelExtensions.kc']['_PrelinkKCID'] == pre['BaseSystemKernelExtensions.kc']['_BootKCID'], 'unmatched base system')
    return (libs, providers)


def resolve(symbol, deps, providers):
    matches = providers.get(symbol, set())
    check(matches, 'missing ' + symbol)
    valid = matches.intersection(deps)
    if 'com.apple.kernel' in matches and any((k.startswith('com.apple.kpi.') for k in deps)):
        valid.add('com.apple.kernel')
    check(valid, 'undeclared supplier ' + symbol)
    return sorted(valid)[0]


def audit(inputs, folder):
    osinfo = plistlib.loads((folder / 'SystemVersion.plist').read_bytes())
    check(osinfo['ProductBuildVersion'] == '25G83' and osinfo['ProductVersion'] == '26.6.2', 'recovery version')
    libs, providers = index(folder)
    report = {'build': '25G83', 'version': '26.6.2', 'source': 'Local recovery collection only', 'limit': 'kernel exports grouped, specific KPI allowlists, object layouts and runtime matching untested', 'collections': FILES, 'modules': {}}
    for name, (deps, syms) in sorted(inputs.items()):
        actual = {}
        for key, want in deps.items():
            item = libs[key]
            low = item.get('OSBundleCompatibleVersion', item['CFBundleVersion'])
            high = item['CFBundleVersion']
            check(version(low) <= version(want) <= version(high), name + ' incompatible with ' + key)
            actual[key] = {'floor': low, 'required': want, 'provided': high}
        rows = [(s, resolve(s, deps, providers)) for s in syms]
        report['modules'][name] = {'linked': len(rows), 'dependencies': actual, 'suppliers': dict(collections.Counter((v for k, v in rows)))}
    check(set(report['modules']) == {'PhxBringup', 'PhxAccel'} and version('8.0.0d0') < version('8.0') and (version('1.0.0b1') < version('1.0.0')), 'module count or ordering')
    for probe in ('_x5_nonexistent_test', '_expected'):
        try:
            resolve(probe, {}, {'_expected': {'com.apple.iokit.IOPCIFamily'}})
        except ValueError:
            pass
        else:
            raise RuntimeError('accepted invalid import')
    return report
