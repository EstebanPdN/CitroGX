"""Build-time constant folding for fixed 65C816 tile overlays.

This module has no dependencies on a file format, an emulator or a device.
Inputs are a sparse mapping of instruction bytes, initial constants and the
permitted output interval. The result contains only final values and the set
of input addresses used to derive them.
"""

# Only absolute jumps and calls are allowed. The path is independent of RAM.
_WIDTH = {
    0xa9: 2, 0xad: 2, 0xbd: 2, 0xa2: 2, 0xa0: 2, 0xb6: 1,
    0x8d: 2, 0x9d: 2, 0x99: 2, 0x8f: 3, 0x9c: 2, 0x9e: 2, 0x8e: 2, 0x8c: 2,
    0x1a: 0, 0x3a: 0, 0xaa: 0, 0x8a: 0, 0xa8: 0, 0x98: 0,
    0xe8: 0, 0xc8: 0, 0xca: 0, 0x88: 0, 0x18: 0, 0x38: 0, 0xb8: 0,
    0x69: 2, 0x29: 2, 0x25: 1, 0x01: 1, 0x20: 2, 0x4c: 2, 0x60: 0,
}


def _byte(code, address):
    value = code.get(address)
    if value is None:
        raise ValueError(f'missing byte at ${address:06x}')
    if not isinstance(value, int) or not 0 <= value <= 0xff:
        raise ValueError(f'invalid byte at ${address:06x}')
    return value


def _flatten(code, start, used, max_steps, max_calls):
    """Inline fixed calls and jumps. Reject cycles even when writes repeat."""
    bank = start & 0xff0000
    address = start
    returns = ()
    seen = set()
    for _ in range(max_steps):
        key = address, returns
        if key in seen:
            raise ValueError(f'control-flow cycle at ${address:06x}')
        seen.add(key)
        if address >= bank + 0x10000:
            raise ValueError('instruction path leaves program bank')
        op = _byte(code, address)
        if op in (0x06, 0x26):
            raise ValueError(f'direct-page RAM write at ${address:06x}')
        if op not in _WIDTH:
            raise ValueError(f'unsupported byte ${op:02x} at ${address:06x}')
        end = address + 1 + _WIDTH[op]
        if end > bank + 0x10000:
            raise ValueError(f'instruction leaves bank at ${address:06x}')
        operand = sum(_byte(code, i) << (8 * (i - address - 1)) for i in range(address + 1, end))
        used.update(range(address, end))
        if op == 0x60:  # RTS
            if not returns:
                return
            address, returns = returns[-1], returns[:-1]
        elif op in (0x20, 0x4c):  # JSR, JMP
            if op == 0x20:
                if len(returns) >= max_calls:
                    raise ValueError(f'call depth exceeded at ${address:06x}')
                returns += (end,)
            address = bank | operand
        else:
            yield address, op, operand
            address = end
    raise ValueError('instruction limit exceeded')


def compile_overlay(code, entry, *, first, end, data_bank, direct_bank=0,
                    a=0, x=0, y=0, carry=0, max_steps=65536, max_calls=32):
    """Return (writes, addresses) or raise ValueError on an unsupported path.

    Use 24-bit byte addresses for code, entry and [first, end). Each write
    is a pair (word index relative to first, value) in ascending index order.
    The address set includes every byte of the inlined instructions.

    A, X and Y are 16-bit constants. Arithmetic is binary. Absolute memory
    operands select data_bank (0..255). Direct page starts at zero in bank
    zero. Set direct_bank to model a bank alias. Inputs and outputs must be
    disjoint. A read must follow writes to both of its bytes on this path.
    Only fixed absolute jumps, calls and returns are accepted.
    """
    if not 0 <= first < end <= 0x1000000 or (first | end) & 1:
        raise ValueError('output must be an even, nonempty 24-bit interval')
    if not 0 <= entry < 0x1000000 or not 0 <= data_bank <= 255 or not 0 <= direct_bank <= 255:
        raise ValueError('invalid entry address or bank')
    if carry not in (0, 1) or any(not 0 <= n <= 0xffff for n in (a, x, y)):
        raise ValueError('invalid initial register')
    if max_steps < 1 or max_calls < 0:
        raise ValueError('invalid path limits')
    data = data_bank << 16
    direct = direct_bank << 16
    used = set()
    known = {}

    def read(addr):
        if addr not in known or addr + 1 not in known:
            raise ValueError(f'depends on RAM at ${addr:06x} from ${at:06x}')
        return known[addr] | known[addr + 1] << 8

    def write(addr, value):
        if not first <= addr < end - 1:
            raise ValueError(f'write outside output at ${addr:06x} from ${at:06x}')
        known[addr] = value & 255
        known[addr + 1] = value >> 8

    for at, op, arg in _flatten(code, entry, used, max_steps, max_calls):
        if op == 0xa9:
            a = arg
        elif op == 0xa2:
            x = arg
        elif op == 0xa0:
            y = arg
        elif op in (0xad, 0xbd):
            a = read(data + arg + (x if op == 0xbd else 0))
        elif op == 0xb6:
            x = read(direct + ((arg + y) & 0xffff))
        elif op == 0x01:
            a |= read(data + read(direct + ((arg + x) & 0xffff)))
        elif op == 0x25:
            a &= read(direct + arg)
        elif op in (0x8d, 0x9d, 0x99):
            offset = x if op == 0x9d else y if op == 0x99 else 0
            write(data + arg + offset, a)
        elif op == 0x8f:
            write(arg, a)
        elif op in (0x9c, 0x9e):
            write(data + arg + (x if op == 0x9e else 0), 0)
        elif op in (0x8e, 0x8c):
            write(data + arg, x if op == 0x8e else y)
        elif op in (0x1a, 0x3a):
            a = (a + (1 if op == 0x1a else -1)) & 0xffff
        elif op in (0xe8, 0xca):
            x = (x + (1 if op == 0xe8 else -1)) & 0xffff
        elif op in (0xc8, 0x88):
            y = (y + (1 if op == 0xc8 else -1)) & 0xffff
        elif op == 0xaa:
            x = a
        elif op == 0x8a:
            a = x
        elif op == 0xa8:
            y = a
        elif op == 0x98:
            a = y
        elif op in (0x18, 0x38):
            carry = int(op == 0x38)
        elif op == 0x69:
            carry, a = divmod(a + arg + carry, 65536)
        elif op == 0x29:
            a &= arg
        elif op != 0xb8:  # CLV has no observable effect on a fixed path.
            raise ValueError(f'unsupported operation at ${at:06x}')

    if not used.isdisjoint(known):
        raise ValueError('output overlaps instruction bytes')
    words = []
    for addr in sorted({byte & ~1 for byte in known}):
        if addr not in known or addr + 1 not in known:
            raise ValueError(f'partial word at ${addr:06x} requires prior RAM')
        words.append(((addr - first) // 2, read(addr)))
    return tuple(words), frozenset(used)
