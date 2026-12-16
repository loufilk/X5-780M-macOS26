"""Check the small translated shader set without executing any AMD machine code."""
from collections import Counter
import hashlib
import json
from pathlib import Path
import re
import subprocess

from source import check

HERE = Path(__file__).resolve().parent
KINDS = {'32': 'CS', '1': 'VS', '16': 'FS'}
PATTERN = re.compile(r'X5 (ACO|RADV) ISA gfx1103 (32|16|1) (32|64) ([1-9]\d{0,3}) ([a-f0-9]+)')


def traces(text):
    aco, pipeline = [], []
    for line in text.splitlines():
        if not line.startswith(('X5 ACO ISA', 'X5 RADV ISA')):
            continue
        match = PATTERN.fullmatch(line)
        check(match, 'wrong architecture or malformed shader record')
        source, stage, wave, size, payload = match.groups()
        check(0 < int(size) <= 4096 and not int(size) % 4 and int(size)*2 == len(payload),
              'invalid executable length')
        key = (KINDS[stage], int(wave), bytes.fromhex(payload))
        (aco if source == 'ACO' else pipeline).append(key)
    check(len(aco) == 10 and len(pipeline) == 7, 'shader coverage changed')
    check(not (Counter(pipeline) - Counter(aco)), 'RADV code differs from ACO')
    check(Counter((s, w) for s, w, _ in pipeline) ==
          {('CS', 32): 1, ('CS', 64): 2, ('VS', 64): 2, ('FS', 64): 2}, 'stage or wave mismatch')
    return aco, pipeline


def signature(key):
    stage, wave, binary = key
    return dict(stage=stage, wave=wave, bytes=len(binary), sha256=hashlib.sha256(binary).hexdigest())


def decode(key, tmp):
    stage, wave, binary = key
    flags = ['-mcpu=gfx1103', '-mattr=+wavefrontsize%d,-wavefrontsize%d' % (wave, 96-wave)]
    def run(*args, data=None):
        proc = subprocess.run(args, input=data, cwd=tmp, text=True, capture_output=True, timeout=20)
        check(not proc.returncode and not proc.stderr.strip(), 'LLVM target or decoding error')
        return proc.stdout

    # Package exact original octets in a temporary object. Do not reassemble
    # disassembled text or use re-encoded bytes for the pipeline identity check.
    data = '.text\n.globl x5\nx5:\n.byte '+','.join(hex(b) for b in binary)+'\n'
    run('llvm-mc', '-triple=amdgcn-amd-amdhsa', *flags, '-filetype=obj', '-o', 'x5.o', data=data)
    listing = run('llvm-objdump', '-d', *['-'+f for f in flags], 'x5.o')
    check('elf64-amdgpu' in listing and 'gfx1103"' in listing and '<unknown>' not in listing,
          'wrong or unknown machine code')
    instructions = []
    branches = []
    offset = 0
    for line in listing.splitlines():
        if '//' not in line:
            continue
        asm, words = line.rsplit('//', 1)
        address, words = words.split(':', 1)
        op = asm.strip().split()[0]
        check(int(address, 16) == offset and not op.startswith('.'), 'noncontiguous decoder output')
        if '<x5+' in words:
            target = re.search(r'<x5\+0x([0-9a-fA-F]+)>$', words)
            check(target and 'branch' in op, 'unrecognized destination')
            branches.append(int(target[1], 16))
            words = words[:target.start()]
        raw = b''.join(int(w, 16).to_bytes(4, 'little') for w in words.split())
        check(len(raw) in (4, 8, 12) and raw == binary[offset:offset+len(raw)], 'object bytes changed')
        instructions.append((op, offset, raw))
        offset += len(raw)
    check(offset == len(binary) and instructions[-1][0] == 's_endpgm', 'incomplete shader')
    check(set(branches) <= {rec[1] for rec in instructions}, 'branch into non-code')
    # Independent encoding diagnostics. LLVM 23 can truncate the printed mixed
    # precision immediate to 16 bits. Keep this visible and never reuse that output.
    rendered = run('llvm-mc', '-triple=amdgcn-amd-amdhsa', *flags, '--disassemble', '--show-encoding',
                   data=' '.join(hex(b) for b in binary)+'\n')
    enc = re.findall(r'^\s*(\S+).*?;\s*encoding: \[([^\]]+)\]', rendered, re.M)
    check(len(enc) == len(instructions), 'decoder count mismatch')
    differences = []
    for (op, address, raw), (printed, values) in zip(instructions, enc):
        check(op == printed, 'decoder mnemonic mismatch')
        emitted = bytes(int(v, 16) for v in values.split(','))
        if raw == emitted:
            continue
        check(stage == 'FS' and op in ('v_fma_mixhi_f16', 'v_fma_mixlo_f16') and
              len(raw) == 12 and raw[-4:] == bytes.fromhex('8180803b') and
              emitted == raw[:-2]+b'\0\0', 'unrecognized LLVM re-encoding difference')
        differences.append(dict(op=op, offset=address, original='3b808081', rendered='00008081'))
    return dict(**signature(key), instructions=len(instructions), reencoding_differences=differences)


def checked_trace(text):
    aco, pipeline = traces(text)
    lock = json.loads((HERE/'isa.json').read_text(encoding='utf8'))
    def ordered(keys):
        return sorted(map(signature, keys), key=lambda row: row['sha256'])
    check(lock == dict(aco=ordered(aco), pipeline=ordered(pipeline)), 'unexpected shader digest')
    return aco, pipeline


def mutations(text):
    # Exercise the two independent inputs before invoking either LLVM tool.
    lines = [s for s in text.splitlines() if s.startswith(('X5 ACO ISA', 'X5 RADV ISA'))]
    rejected = 0
    def refuse(items):
        nonlocal rejected
        try:
            checked_trace('\n'.join(items))
        except ValueError:
            rejected += 1
        else:
            raise ValueError('invalid shader record accepted')
    for i, line in enumerate(lines):
        head, code = line.rsplit(' ', 1)
        before, after = lines[:i], lines[i+1:]
        flip = '0' if code[0] != '0' else '1'
        for values in ([], [line, line], [head+' '+flip+code[1:]], [line[:-2]],
                       [line.replace('gfx1103', 'gfx1030')], [line+'0']):
            refuse(before+values+after)
    # Inconsistent transport and a coordinated code substitution must both fail.
    for role in ('RADV', 'ACO', 'BOTH'):
        changed = []
        for line in lines:
            head, code = line.rsplit(' ', 1)
            if role == 'BOTH' or role in head:
                code = ('0' if code[0] != '0' else '1')+code[1:]
            changed.append(head+' '+code)
        refuse(changed)
    check(rejected == 105, 'instruction control coverage')
    return rejected


def audit(text, stats, tmp):
    aco, pipeline = checked_trace(text)
    rejected = mutations(text)
    records = {key: decode(key, tmp) for key in sorted(set(aco))}
    def summary(row):
        return row['stage'], row['bytes'], row['instructions']
    check(Counter(summary(records[k]) for k in pipeline) == Counter(map(summary, stats)),
          'decoded instruction counts disagree with RADV')
    return dict(target='gfx1103', mutations_rejected=rejected, compiler_records=len(aco), matched_pipeline_records=len(pipeline),
                distinct_programs=len(records), executed=False, pipeline_bytes=sum(len(k[2]) for k in pipeline),
                pipeline_instructions=sum(records[k]['instructions'] for k in pipeline),
                pipeline_reencoding_differences=sum(len(records[k]['reencoding_differences']) for k in pipeline),
                programs=list(records.values()))
