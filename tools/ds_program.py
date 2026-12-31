"""Pack linked vertex programs into immutable PICA200 uploads during a build.

Inputs are the raw instruction and operand descriptor words from the shader
assembler. They must already be valid PICA code. Uniform locations and the
choice of entry point belong to the port's shader interface.
"""


def _words(values, maximum):
    words = tuple(values)
    if not 1 <= len(words) <= maximum or any(
        not isinstance(v, int) or not 0 <= v <= 0xffffffff for v in words
    ):
        raise ValueError("Invalid PICA data or transfer length")
    return words


def write(register, *values, mask=15, increment=False):
    """Produce an even number of words for one register transfer."""
    data = _words(values, 256)
    end = register + (len(data) if increment else 1)
    if not 0 <= register < end <= 0x300 or not 0 <= mask <= 15:
        raise ValueError("Invalid PICA register range or byte mask")
    header = (int(bool(increment)) << 31) | ((len(data) - 1) << 20) | (mask << 16) | register
    return (data[0], header, *data[1:]) + (() if len(data) & 1 else (0,))


def constant(row, x, y, z, w):
    """Pack a float24 row from four raw 24-bit components in XYZW order."""
    if not 0 <= row < 96 or any(not 0 <= part < 1 << 24 for part in (x, y, z, w)):
        raise ValueError("Invalid float24 constant")
    return write(0x2c0, row, w << 8 | z >> 16, (z & 65535) << 16 | y >> 8,
                 (y & 255) << 24 | x, increment=True)


def vertex_upload(instructions, descriptors, *, colour=True):
    """Upload vertex-only code and select position, optional colour and UV0.

    Output registers are contiguous, starting at o0. Multiple vertex entries
    can share this upload. Set register 0x2ba to 0x7fff0000 | entry before
    the first draw and on subsequent entry changes.
    """
    code = _words(instructions, 512)
    masks = _words(descriptors, 128)
    packet = []

    def add(*args, **kwargs):
        packet.extend(write(*args, **kwargs))

    add(0x229, 0, mask=3)
    add(0x253, 0, mask=3)
    add(0x244, 0, mask=1)
    add(0x2cb, 0)
    for start in range(0, len(code), 128):
        add(0x2cc, *code[start:start+128])
    add(0x2bf, 1)
    add(0x2d5, 0)
    add(0x2d6, *masks)
    outputs = [0x03020100]
    if colour:
        outputs.append(0x0b0a0908)
    outputs.append(0x1f1f0d0c)
    last = len(outputs) - 1
    add(0x2bd, (1 << len(outputs)) - 1)
    add(0x24a, last)
    add(0x251, last)
    add(0x25e, last, mask=1)
    add(0x04f, len(outputs), *outputs, *([0x1f1f1f1f] * (7 - len(outputs))), increment=True)
    add(0x064, 1)
    add(0x06f, 0x103 if colour else 0x101)  # Clocks of position, colour and coordinate 0.
    add(0x229, 0, mask=10)
    add(0x252, 0)
    add(0x254, 0)
    add(0x289, 0xa0000000)
    return tuple(packet)
