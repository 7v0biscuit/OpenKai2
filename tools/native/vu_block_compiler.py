# SPDX-License-Identifier: GPL-3.0-only
"""Compile whole VU1 microprograms to C++ with the pipeline resolved ahead of time."""
import re
import struct

LANES = 'xyzw'
FMAC = re.compile(r'^MI_(ADD|SUB|MUL|MADD|MSUB|MAX|MINI)(A?)([xyzwiq]?)$')
BRANCHES = {'MI_B', 'MI_BAL', 'MI_JR', 'MI_JALR', 'MI_IBEQ', 'MI_IBNE', 'MI_IBGEZ', 'MI_IBGTZ', 'MI_IBLEZ', 'MI_IBLTZ'}
CLIP_READS = {'MI_FCAND', 'MI_FCEQ', 'MI_FCGET', 'MI_FCOR'}
MAC_READS = {'MI_FMAND', 'MI_FMEQ', 'MI_FMOR'}
MAX_BLOCKS = 1500


class Unsupported(Exception):
    pass


def bits(code, shift, width=5):
    return (code >> shift) & ((1 << width) - 1)


def signed11(code):
    return bits(code, 0, 10) - (0x400 if code & 0x400 else 0)


def immediate15(code):
    return ((code >> 10) & 0x7800) | (code & 0x7FF)


def lane_mask(code):
    field = bits(code, 21, 4)
    return sum(1 << lane for lane in range(4) if field & (8 >> lane))


class Upper:
    def __init__(self, name, code):
        self.name, self.code = name, code
        self.mask = lane_mask(code)
        self.fd, self.fs, self.ft = bits(code, 6), bits(code, 11), bits(code, 16)
        self.reads, self.write, self.kind = [], 0, 'nop'
        self.flags = self.clip = False
        if name == 'MI_NOP':
            return
        match = FMAC.match(name)
        if match:
            self.op, accumulate, self.operand = match.groups()
            self.accumulate = bool(accumulate)
            self.kind = 'fmac'
            self.flags = self.op not in ('MAX', 'MINI')
            self.write = 0 if self.accumulate else self.fd
            self.reads = [(self.fs, self.mask)]
            if self.operand == '':
                self.reads.append((self.ft, self.mask))
            elif self.operand in LANES:
                self.reads.append((self.ft, 1 << LANES.index(self.operand)))
        elif name in ('MI_OPMULA', 'MI_OPMSUB'):
            self.kind, self.flags = 'outer', True
            self.accumulate = name == 'MI_OPMULA'
            self.write = 0 if self.accumulate else self.fd
            self.reads = [(self.fs, self.mask), (self.ft, self.mask)]
        elif name == 'MI_ABS' or name.startswith(('MI_FTOI', 'MI_ITOF')):
            self.kind, self.write = 'convert', self.ft
            self.reads = [(self.fs, self.mask)]
        elif name == 'MI_CLIP':
            self.kind, self.clip = 'clip', True
            self.reads = [(self.fs, self.mask), (self.ft, 8)]
        else:
            raise Unsupported(name)


class Lower:
    def __init__(self, name, code):
        self.name, self.code = name, code
        self.mask = lane_mask(code)
        self.id, self.fs, self.ft = bits(code, 6), bits(code, 11), bits(code, 16)
        self.id &= 15
        self.vis, self.vit = self.fs & 15, self.ft & 15
        self.fsf, self.ftf = bits(code, 21, 2), bits(code, 23, 2)
        self.reads, self.write = [], 0
        self.vi_reads, self.vi_write, self.vi_cycles = [], 0, 1
        self.nop = self.skip_vf = self.reads_flags = False
        self.divide = 0
        self.stalls_q = self.kick = self.branch = self.clip = False
        short = name[3:] if name else None
        if short is None:
            self.nop = True
        elif short in ('IADD', 'ISUB', 'IAND', 'IOR'):
            self.vi_reads, self.vi_write = [self.vis, self.vit], self.id
            self.nop = not self.id
        elif short in ('IADDI', 'IADDIU', 'ISUBIU'):
            self.vi_reads, self.vi_write = [self.vis], self.vit
            self.nop = not self.vit
        elif short == 'MOVE':
            self.reads, self.write = [(self.fs, self.mask)], self.ft
            self.nop = not self.ft or self.ft == self.fs
        elif short == 'MR32':
            self.reads = [(self.fs, sum(1 << ((lane + 1) & 3) for lane in range(4) if self.mask >> lane & 1))]
            self.write, self.nop = self.ft, not self.ft
        elif short in ('LQ', 'LQI', 'LQD'):
            self.vi_reads, self.write = [self.vis], self.ft
            if short != 'LQ':
                self.vi_write = self.vis
            if not self.ft:
                if self.vi_write:
                    self.skip_vf = True
                else:
                    self.nop = True
        elif short in ('SQ', 'SQI', 'SQD'):
            self.reads, self.vi_reads = [(self.fs, self.mask)], [self.vit]
            if short != 'SQ':
                self.vi_write = self.vit
        elif short in ('ILW', 'ILWR'):
            self.vi_reads, self.vi_write, self.vi_cycles = [self.vis], self.vit, 4
            self.nop = not self.vit
        elif short in ('ISW', 'ISWR'):
            self.vi_reads = [self.vis, self.vit]
        elif short == 'MFIR':
            self.vi_reads, self.write, self.nop = [self.vis], self.ft, not self.ft
        elif short == 'MTIR':
            self.reads, self.vi_write, self.nop = [(self.fs, 1 << self.fsf)], self.vit, not self.vit
        elif short in ('DIV', 'SQRT', 'RSQRT'):
            self.divide = 13 if short == 'RSQRT' else 7
            self.reads = [(self.ft, 1 << self.ftf)]
            if short != 'SQRT':
                self.reads.insert(0, (self.fs, 1 << self.fsf))
        elif short == 'WAITQ':
            self.stalls_q = True
        elif short in ('XTOP', 'XITOP'):
            self.vi_write, self.nop = self.vit, not self.vit
        elif short in ('FCAND', 'FCEQ', 'FCOR'):
            self.vi_write, self.reads_flags = 1, True
        elif short == 'FCGET':
            self.vi_write, self.reads_flags = self.vit, True
            self.nop = not self.vit
        elif short == 'FCSET':
            self.clip = True
        elif short in ('FMAND', 'FMEQ', 'FMOR'):
            self.vi_reads, self.vi_write, self.reads_flags = [self.vis], self.vit, True
            self.nop = not self.vit
        elif short == 'XGKICK':
            self.vi_reads, self.kick = [self.vis], True
        elif name in BRANCHES:
            self.branch = True
            if short in ('IBEQ', 'IBNE'):
                self.vi_reads = [self.vis, self.vit]
            elif short in ('JR', 'JALR') or short.startswith('IB'):
                self.vi_reads = [self.vis]
            if short in ('BAL', 'JALR'):
                self.vi_write = self.vit
            links = short == 'BAL' and self.vit
            if short not in ('JR', 'JALR') and signed11(code) == 1 and not links:
                self.branch, self.nop = False, True
        else:
            raise Unsupported(name)


class Pipe:
    """Cycles left before each result is available."""

    def __init__(self, key=None):
        self.vf, self.vi = {}, {}
        self.q = self.kick = self.backup = 0
        self.clip, self.mac = [], []
        if key:
            vf, vi, self.q, self.kick, self.backup, clip, mac = key
            self.vf, self.vi = {reg: list(lanes) for reg, lanes in vf}, dict(vi)
            self.clip, self.mac = list(clip), list(mac)

    def key(self):
        return (tuple(sorted((reg, tuple(lanes)) for reg, lanes in self.vf.items())), tuple(sorted(self.vi.items())),
                self.q, self.kick, self.backup, tuple(self.clip), tuple(self.mac))

    def advance(self, count):
        self.vf = {reg: left for reg, lanes in self.vf.items()
                   if any(left := [max(0, lane - count) for lane in lanes])}
        self.vi = {reg: left - count for reg, left in self.vi.items() if left > count}

    def settle(self):
        self.vf = {reg: left for reg, lanes in self.vf.items()
                   if any(left := [0 if lane == 1 else lane for lane in lanes])}
        self.vi = {reg: left for reg, left in self.vi.items() if left != 1}

    def read_stall(self, reads):
        return max((self.vf[reg][lane] for reg, mask in reads if reg in self.vf
                    for lane in range(4) if mask >> lane & 1), default=0)

    def write(self, reg, mask):
        if reg:
            lanes = self.vf.setdefault(reg, [0] * 4)
            for lane in range(4):
                if mask >> lane & 1:
                    lanes[lane] = 4


EMPTY = Pipe().key()


class Program:
    def __init__(self, decode_upper, decode_lower, start, code, symbol):
        self.start, self.count, self.symbol = start, len(code) // 8, symbol
        self.words = [struct.unpack_from('<II', code, i * 8) for i in range(self.count)]
        self.decode_upper, self.decode_lower = decode_upper, decode_lower
        self.decoded = {}
        self.blocks, self.order, self.immediates = {}, [], {}
        self.returns, self.jumps, self.routines = [], [], {}
        self.reads_clip = self.reads_mac = False
        for lower, upper in self.words:
            if not upper >> 31:
                name = decode_lower(lower)
                self.reads_clip |= name in CLIP_READS
                self.reads_mac |= name in MAC_READS
        self.entries = [pc for pc in self.entry_points() if self.supported(pc)]

    def entry_points(self):
        points = [self.start]
        for index, (_, upper) in enumerate(self.words):
            if upper >> 30 & 1 and index + 2 < self.count:
                points.append(self.start + index + 2)
        return sorted(set(points))

    def supported(self, pc):
        try:
            self.scan(pc)
            return True
        except Unsupported:
            return False

    def instruction(self, pc):
        index = pc - self.start
        if not 0 <= index < self.count:
            raise Unsupported('outside program')
        if pc not in self.decoded:
            lower, upper = self.words[index]
            self.decoded[pc] = (Upper(self.decode_upper(upper), upper),
                                Lower(None if upper >> 31 else self.decode_lower(lower), lower))
        return self.decoded[pc]

    def scan(self, pc):
        """Return the instructions of the block at pc, and whether it ends the program."""
        body, ending = [], None
        while True:
            upper, lower = self.instruction(pc)
            finishes = upper.code >> 30 & 1
            if (lower.branch or finishes) and ending or lower.branch and finishes:
                raise Unsupported('delay slot')
            body.append(pc)
            if ending:
                return body, ending == 'end'
            if finishes:
                ending = 'end'
            elif lower.branch:
                ending = 'branch'
            pc += 1

    def exits(self, routine):
        """Return the register jumps a called routine can leave through, stepping over nested calls."""
        if routine not in self.routines:
            found, seen, waiting = set(), set(), [] if routine is None else [routine]
            while waiting:
                pc = waiting.pop()
                if pc in seen:
                    continue
                seen.add(pc)
                try:
                    body, ends = self.scan(pc)
                except Unsupported:
                    continue
                if ends:
                    continue
                branch = body[-2]
                lower = self.instruction(branch)[1]
                if lower.name == 'MI_JR':
                    found.add(branch)
                    continue
                if lower.name not in ('MI_B', 'MI_BAL', 'MI_JALR'):
                    waiting.append((branch + 1 + signed11(lower.code)) & 0x7FF)
                waiting.append((branch + 1 + signed11(lower.code)) & 0x7FF if lower.name == 'MI_B' else body[-1] + 1)
            self.routines[routine] = found
        return self.routines[routine]

    def constant(self, value):
        if value not in self.immediates:
            self.immediates[value] = len(self.immediates)
        return f'{self.symbol}_k[{self.immediates[value]}]'

    def label(self, pc, key):
        name = self.blocks.get((pc, key))
        if name is None:
            if len(self.blocks) >= MAX_BLOCKS:
                raise Unsupported('too many blocks')
            name = self.blocks[(pc, key)] = f'b{len(self.blocks)}'
            self.pending.append((pc, key))
        return name

    def compile(self):
        self.pending, self.bodies, jump_text = [], {}, {}
        starts = [(pc, self.label(pc, EMPTY)) for pc in self.entries]
        while True:
            while self.pending:
                pc, key = self.pending.pop()
                self.bodies[(pc, key)] = self.block(pc, key)
            for number, (jump, key) in enumerate(self.jumps):
                callers = [pc for routine, pc in self.returns if jump in self.exits(routine)]
                targets = callers or [pc for _, pc in self.returns]
                jump_text[number] = [(pc, self.label(pc, key)) for pc in sorted(set(targets))]
            if not self.pending:
                break
        lines = []
        values = sorted(self.immediates, key=self.immediates.get) or [0]
        lines.append(f'extern uint32_t {self.symbol}_k[];\nuint32_t {self.symbol}_k[]={{' + ','.join(f'0x{value:08x}u' for value in values) + '};\n')
        lines.append(f'void {self.symbol}(Vu1Run &run) {{\nVU_LOAD\nswitch(run.pc) {{\n')
        lines += [f'case 0x{pc:x}u: goto {name};\n' for pc, name in starts]
        lines.append('default: goto stopped;\n}\n')
        for place, name in self.blocks.items():
            text = self.bodies[place]
            text = re.sub(r'@JUMP(\d+)@', lambda match: ''.join(
                f'case 0x{pc:x}u: goto {target};\n' for pc, target in jump_text[int(match[1])]), text)
            lines.append(f'{name}: {{\n{text}}}\n')
        lines.append('finished:\nrun.finished=true;\nstopped:\nVU_STORE\n}\n')
        return ''.join(lines)

    def block(self, pc, key):
        return Block(self, pc, key).text()


class Block:
    def __init__(self, program, pc, key):
        self.program, self.pc, self.pipe = program, pc, Pipe(key)
        self.out, self.cycles, self.names = [], 0, 0
        self.clip = ['cl'] + [f'c{i}' for i in range(len(self.pipe.clip))]
        self.mac = ['ma'] + [f'm{i}' for i in range(len(self.pipe.mac))]
        self.kick_now = False

    def emit(self, text):
        self.out.append(text + '\n')

    def settle_flags(self, ages, names, count, promote=0):
        ages[:] = [age - count for age in ages]
        while ages and ages[0] <= promote:
            ages.pop(0)
            names.pop(0)

    def advance(self, count):
        if not count:
            return
        pipe = self.pipe
        self.cycles += count
        pipe.advance(count)
        self.settle_flags(pipe.clip, self.clip, count)
        self.settle_flags(pipe.mac, self.mac, count)
        if pipe.q:
            left = max(0, pipe.q - count)
            if pipe.q > 4 >= left:
                self.emit('st=(st&~0x30u)|dv;')
            pipe.q = left
            if not left:
                self.emit('q=qn;')
        if pipe.kick:
            pipe.kick = max(0, pipe.kick - count)
            self.kick_now |= not pipe.kick

    def flush(self):
        text = ''
        if self.pipe.q > 4:
            text += 'st=(st&~0x30u)|dv;'
        if self.pipe.q:
            text += 'q=qn;'
        if self.clip[-1] != 'cl':
            text += f'cl={self.clip[-1]};'
        if self.pipe.kick or self.kick_now:
            text += 'run.kick(run,xk);'
        return text

    def text(self):
        try:
            body, ends = self.program.scan(self.pc)
        except Unsupported:
            return f'{self.flush()}run.pc=0x{self.pc:x}u;goto stopped;\n'
        entry = f'if(VU_RARE(cy<=0)) {{{self.flush()}run.pc=0x{self.pc:x}u;goto stopped;}}\n'
        plans, history = [], []
        probe = Pipe(self.pipe.key())
        for pc in body:
            probe.advance(1)
            probe.q = max(0, probe.q - 1)
            probe.kick = max(0, probe.kick - 1)
            upper, lower = self.program.instruction(pc)
            stall = max(probe.read_stall(upper.reads), probe.read_stall(lower.reads),
                        max((probe.vi.get(reg, 0) for reg in lower.vi_reads), default=0),
                        probe.q if lower.divide or lower.stalls_q else 0)
            if lower.kick:
                stall = max(stall, probe.kick)
            skip_lower = lower.nop
            skip_vf = lower.skip_vf
            if upper.write and upper.write == lower.write:
                if lower.vi_write:
                    skip_vf = True
                else:
                    skip_lower = True
            plan = dict(pc=pc, upper=upper, lower=lower, stall=stall, skip=skip_lower, skip_vf=skip_vf, saves=[],
                        old={})
            if lower.branch and not skip_lower:
                for reg in set(lower.vi_reads):
                    self.delayed_register(plan, plans, reg, stall)
            probe.advance(stall)
            probe.q = max(0, probe.q - stall)
            self.latch(probe, upper, lower)
            plans.append(plan)
        exits = None
        backup = 0
        for plan in plans:
            last = plan is plans[-1]
            if last and not ends:
                lower = plan['lower']
                if lower.vi_write and not lower.reads_flags:
                    backup = lower.vi_write
                    plan['saves'].append('vb')
            result = self.instruction(plan)
            exits = result or exits
        head = f'cy-={self.cycles};\n'
        if ends:
            self.kick_now = False
            self.emit(self.flush() + f'run.pc=0x{body[-1] + 1:x}u;goto finished;')
        else:
            self.leave(exits, backup, body[-1] + 1)
        return entry + head + ''.join(self.out)

    def delayed_register(self, plan, plans, reg, stall):
        if not reg or stall:
            return
        steps = cycles = furthest = 0
        previous = False
        while steps < 4 and cycles < 4:
            if steps == len(plans):
                if self.pipe.backup == reg:
                    previous = True
                    steps += 1
                break
            before = plans[-1 - steps]
            if before['lower'].vi_write == reg:
                if before['lower'].reads_flags:
                    break
                furthest = steps
            elif steps == 0:
                break
            cycles += before['stall'] + 1
            steps += 1
        if not steps:
            return
        if previous:
            plan['old'][reg] = 'vb'
        else:
            name = f'o{plan["pc"]:x}_{reg}'
            plans[-1 - furthest]['saves'].append((name, reg))
            plan['old'][reg] = name

    @staticmethod
    def latch(pipe, upper, lower):
        pipe.write(upper.write, upper.mask)
        pipe.write(lower.write, lower.mask)
        if lower.vi_write:
            pipe.vi[lower.vi_write] = max(pipe.vi.get(lower.vi_write, 0), lower.vi_cycles)
        if lower.divide:
            pipe.q = lower.divide
        if lower.kick:
            pipe.kick = 1

    def leave(self, exits, backup, following):
        pipe = self.pipe
        pipe.settle()
        if pipe.q == 1:
            self.emit('q=qn;')
            pipe.q = 0
        self.settle_flags(pipe.clip, self.clip, 0, 1)
        self.settle_flags(pipe.mac, self.mac, 0, 1)
        for names, prefix, first in ((self.clip, 'c', 'cl'), (self.mac, 'm', 'ma')):
            for index, name in enumerate(names):
                target = f'{prefix}{index - 1}' if index else first
                if target != name:
                    self.emit(f'{target}={name};')
        pipe.backup = backup
        key = pipe.key()
        program = self.program
        kind, condition, target, link = exits
        if kind == 'jump':
            number = len(program.jumps)
            program.jumps.append((target, key))
            self.emit(f'switch(jt) {{\n@JUMP{number}@default:break;\n}}\n{self.flush()}run.pc=jt;goto stopped;')
        else:
            taken = program.label(target, key)
            if condition:
                self.emit(f'if({condition}) goto {taken};\ngoto {program.label(following, key)};')
            else:
                self.emit(f'goto {taken};')
        if link:
            routine = target if kind == 'branch' else None
            if (routine, following) not in program.returns:
                program.returns.append((routine, following))

    def fresh(self, prefix):
        self.names += 1
        return f'{prefix}{self.names}_'

    def instruction(self, plan):
        upper, lower = plan['upper'], plan['lower']
        self.kick_now = False
        self.advance(1)
        self.advance(plan['stall'])
        kick_after = self.kick_now
        for save in plan['saves']:
            if save == 'vb':
                self.emit(f'vb=v{lower.vi_write};')
            else:
                self.emit(f'const uint32_t {save[0]}=v{save[1]};')
        self.commits = []
        self.upper(upper)
        exits = None
        if not plan['skip']:
            if lower.kick and kick_after:
                self.emit('run.kick(run,xk);')
                kick_after = False
            exits = self.lower(lower, plan)
        for text in self.commits:
            self.emit(text)
        if upper.code >> 31:
            value = self.program.words[plan['pc'] - self.program.start][0]
            if value & 0x7FFFFFFF >= 0x7F800000:
                value = value & 0x80000000 | 0x7F7FFFFF
            self.emit(f'iv=vuFill({self.program.constant(value)});')
        self.latch(self.pipe, upper, lower)
        if kick_after:
            self.emit('run.kick(run,xk);')
        self.kick_now = False
        return exits

    @staticmethod
    def vf(reg):
        return f'f{reg}'

    def store(self, reg, value, mask):
        if reg:
            self.commits.append(f'f{reg}={value};' if mask == 15 else f'f{reg}=_mm_blend_ps(f{reg},{value},{mask});')

    def flags(self, value, mask):
        if not mask:
            value = 'vuOne'
        elif mask != 15:
            value = f'_mm_blend_ps(vuOne,{value},{mask})'
        name = self.fresh('r')
        self.emit(f'const __m128 {name}={value};')
        self.commits.append(f'VU_FLAGS({name});')
        if self.program.reads_mac:
            mac = self.fresh('mx')
            self.emit(f'const uint32_t {mac}=vuMac({name});')
            self.mac.append(mac)
            self.pipe.mac.append(4)

    def set_clip(self, value):
        name = self.fresh('cx')
        self.emit(f'const uint32_t {name}={value};')
        if self.program.reads_clip:
            self.clip.append(name)
            self.pipe.clip.append(4)
        else:
            self.commits.append(f'cl={name};')

    def upper(self, op):
        if op.kind == 'nop':
            return
        fs, ft, mask = self.vf(op.fs), self.vf(op.ft), op.mask
        if op.kind == 'clip':
            self.set_clip(f'vuClip({self.clip[-1]},{fs},{ft})')
            return
        name = self.fresh('u')
        if op.kind == 'convert':
            if not op.ft:
                return
            self.emit(f'const __m128 {name}=vu{op.name[3:]}({fs});')
            self.store(op.ft, name, mask)
            return
        if op.kind == 'outer':
            product = f'_mm_mul_ps(_mm_shuffle_ps({fs},{fs},0xC9),_mm_shuffle_ps({ft},{ft},0xD2))'
            self.emit(f'const __m128 {name}=' + (product if op.accumulate else f'_mm_sub_ps(ac,{product})') + ';')
        else:
            wide = mask == 15
            second = {'': ft, 'i': 'iv', 'q': 'vuFill1(q)'}.get(op.operand)
            if second is None:
                second = f'_mm_shuffle_ps({ft},{ft},{LANES.index(op.operand) * 0x55})'
            clamp_first = clamp_second = False
            if op.op == 'SUB' and not op.accumulate:
                clamp_first = clamp_second = wide
            elif op.op == 'MUL' and not op.accumulate:
                clamp_first, clamp_second = True, wide
            elif op.op == 'MUL' and op.operand and op.operand in LANES:
                clamp_first, clamp_second = True, wide and op.operand == 'w'
            elif op.op == 'MADD' and op.operand and op.operand in LANES:
                clamp_first = True
            first = f'vuClamp({fs})' if clamp_first else fs
            if clamp_second and op.operand != 'i':
                second = f'vuClamp({second})'
            if op.op == 'SUB' and not op.operand and op.fs == op.ft:
                value = '_mm_setzero_ps()'
            elif op.op in ('ADD', 'SUB', 'MUL'):
                value = f'_mm_{op.op.lower()}_ps({first},{second})'
            elif op.op == 'MADD':
                product = f'_mm_mul_ps({first},{second})'
                value = f'_mm_add_ps(ac,{product})' if op.accumulate else f'_mm_add_ps({product},ac)'
            elif op.op == 'MSUB':
                value = f'_mm_sub_ps(ac,_mm_mul_ps({first},{second}))'
            else:
                value = f'vu{"Max" if op.op == "MAX" else "Min"}({first},{second})'
            self.emit(f'const __m128 {name}={value};')
        if op.flags:
            self.flags(name, mask)
        if op.accumulate:
            self.commits.append(f'ac={name};' if mask == 15 else f'ac=_mm_blend_ps(ac,{name},{mask});')
        else:
            self.store(op.fd, name, mask)

    @staticmethod
    def vi(reg):
        return f'v{reg}' if reg else '0u'

    def set_vi(self, reg, value):
        if reg:
            name = self.fresh('i')
            self.emit(f'const uint32_t {name}={value};')
            self.commits.append(f'v{reg}={name};')

    def address(self, reg, offset=0):
        if not reg:
            return f'mem+0x{(offset & 0x3FF) << 4:x}'
        return f'mem+(((v{reg}+{offset & 0xFFFF}u)&0x3ffu)<<4)'

    def lower(self, op, plan):
        short, code, mask = op.name[3:], op.code, op.mask
        vis, vit = self.vi(op.vis), self.vi(op.vit)
        fs, ft = self.vf(op.fs), self.vf(op.ft)
        if short in ('IADD', 'ISUB', 'IAND', 'IOR'):
            sign = {'IADD': '+', 'ISUB': '-', 'IAND': '&', 'IOR': '|'}[short]
            self.set_vi(op.id, f'({vis}{sign}{vit})&0xffffu')
        elif short == 'IADDI':
            value = bits(code, 6)
            self.set_vi(op.vit, f'({vis}+{(value - 32 if value & 16 else value) & 0xFFFF}u)&0xffffu')
        elif short in ('IADDIU', 'ISUBIU'):
            self.set_vi(op.vit, f'({vis}{"+" if short == "IADDIU" else "-"}{immediate15(code)}u)&0xffffu')
        elif short == 'MOVE':
            self.move(op, plan, fs)
        elif short == 'MR32':
            self.move(op, plan, f'_mm_shuffle_ps({fs},{fs},0x39)')
        elif short in ('LQ', 'LQI', 'LQD'):
            if short == 'LQD':
                place = self.address(op.vis, -1)
            else:
                place = self.address(op.vis, signed11(code) if short == 'LQ' else 0)
            if not plan['skip_vf']:
                self.move(op, plan, f'_mm_loadu_ps((const float*)({place}))')
            if short != 'LQ':
                self.set_vi(op.vis, f'({vis}{"+" if short == "LQI" else "-"}1u)&0xffffu')
        elif short in ('SQ', 'SQI', 'SQD'):
            if short == 'SQD':
                place = self.address(op.vit, -1)
            else:
                place = self.address(op.vit, signed11(code) if short == 'SQ' else 0)
            self.emit(f'vuStore<{mask}>({place},{fs});')
            if short != 'SQ':
                self.set_vi(op.vit, f'({vit}{"+" if short == "SQI" else "-"}1u)&0xffffu')
        elif short in ('ILW', 'ILWR'):
            lane = next((i for i in range(4) if mask >> i & 1), 3)
            place = self.address(op.vis, signed11(code) if short == 'ILW' else 0)
            self.set_vi(op.vit, f'vuHalf({place}+{lane * 4})')
        elif short in ('ISW', 'ISWR'):
            place = self.address(op.vis, signed11(code) if short == 'ISW' else 0)
            self.emit(f'vuStoreInt<{mask}>({place},{vit});')
        elif short == 'MFIR':
            self.move(op, plan, f'_mm_castsi128_ps(_mm_set1_epi32(int32_t(int16_t({vis}))))')
        elif short == 'MTIR':
            self.set_vi(op.vit, f'uint32_t(_mm_extract_epi16(_mm_castps_si128({fs}),{op.fsf * 2}))')
        elif short in ('DIV', 'RSQRT'):
            self.emit(f'qn=vu{"Div" if short == "DIV" else "Rsqrt"}('
                      f'_mm_shuffle_ps({fs},{fs},{op.fsf * 0x55}),_mm_shuffle_ps({ft},{ft},{op.ftf * 0x55}),dv);')
        elif short == 'SQRT':
            self.emit(f'qn=vuSqrt(_mm_shuffle_ps({ft},{ft},{op.ftf * 0x55}),dv);')
        elif short == 'XTOP':
            self.set_vi(op.vit, 'run.top')
        elif short == 'XITOP':
            self.set_vi(op.vit, 'run.itop')
        elif short in ('FCAND', 'FCEQ', 'FCOR'):
            value = code & 0xFFFFFF
            flag = self.clip[0]
            self.set_vi(1, {'FCAND': f'({flag}&0x{value:x}u)!=0u', 'FCEQ': f'{flag}==0x{value:x}u',
                            'FCOR': f'({flag}|0x{value:x}u)==0xffffffu'}[short])
        elif short == 'FCGET':
            self.set_vi(op.vit, f'{self.clip[0]}&0xfffu')
        elif short == 'FCSET':
            self.set_clip(f'0x{code & 0xFFFFFF:x}u')
        elif short in ('FMAND', 'FMEQ', 'FMOR'):
            flag = self.mac[0]
            self.set_vi(op.vit, {'FMAND': f'{vis}&{flag}', 'FMEQ': f'{vis}=={flag}', 'FMOR': f'{vis}|{flag}'}[short])
        elif short == 'XGKICK':
            self.emit(f'xk={vis};')
        elif op.branch:
            return self.branch(op, plan, short)
        return None

    def move(self, op, plan, value):
        if plan['skip_vf'] or not op.ft:
            return
        name = self.fresh('l')
        self.emit(f'const __m128 {name}={value};')
        self.store(op.ft, name, op.mask)

    def branch(self, op, plan, short):
        pc = plan['pc']
        value = {reg: plan['old'].get(reg, self.vi(reg)) for reg in op.vi_reads}
        link = 0
        if short in ('BAL', 'JALR') and op.vit:
            link = op.vit
        if short in ('JR', 'JALR'):
            self.emit(f'jt={self.vi(op.vis)}&0x7ffu;')
            if link:
                self.set_vi(link, f'{pc + 2}u')
            return 'jump', None, pc, link
        if link:
            self.set_vi(link, f'{pc + 2}u')
        target = (pc + 1 + signed11(op.code)) & 0x7FF
        if short in ('B', 'BAL'):
            return 'branch', None, target, link
        first = value[op.vis]
        test = {'IBEQ': f'{first}=={value.get(op.vit)}', 'IBNE': f'{first}!={value.get(op.vit)}',
                'IBGEZ': f'int16_t({first})>=0', 'IBGTZ': f'int16_t({first})>0', 'IBLEZ': f'int16_t({first})<=0',
                'IBLTZ': f'int16_t({first})<0'}[short]
        name = self.fresh('t')
        self.emit(f'const bool {name}={test};')
        return 'branch', name, target, 0
