"""Offline Nintendo DS texture conversion. Uses only the Python standard library.

Supply raw texels, little-endian BGR555 palette words and, for format 5, a
separate plane of 16-bit block descriptors. The result is a top-down stream
of R, G, B, A bytes. Container parsing and texture tiling belong to the caller.
"""

from struct import Struct


class TextureError(ValueError):
    """The input spans cannot supply a complete texture with the chosen policy."""


_WORD = Struct("<H")
_CLEAR = bytes(4)
# DS 3D textures expand nonzero channels to six bits by appending a one,
# then replicate the two most significant bits to fill an eight-bit channel.
_CHANNEL = tuple(8 * i + 4 + (i >> 3) if i else 0 for i in range(32))


def tex_rgb(colour):
    """Return the three expanded colour channels, ignoring bit 15."""
    return (_CHANNEL[colour & 31], _CHANNEL[(colour >> 5) & 31], _CHANNEL[(colour >> 10) & 31])


def _rgba(word, alpha=255):
    return bytes((*tex_rgb(word), alpha))


def _indexed(source, palette, fmt, zero_transparent, retain_zero_rgb):
    # Build only the expansions that occur in this texture. An unused index
    # must not force an otherwise valid, short palette to contain that colour.
    per_byte = {1: 1, 2: 4, 3: 2, 4: 1, 6: 1}[fmt]
    bits = {1: 5, 2: 2, 3: 4, 4: 8, 6: 3}[fmt]
    mask = (1 << bits) - 1
    explicit = fmt in (1, 6)

    def pixel(value):
        index = value & mask
        if explicit:
            alpha = (value >> bits) * 255 // (255 >> bits)
        elif not index and zero_transparent:
            if not retain_zero_rgb:
                return _CLEAR
            alpha = 0
        else:
            alpha = 255
        if index >= len(palette) // 2:
            raise TextureError("Texture references missing palette colour")
        return _rgba(_WORD.unpack_from(palette, 2 * index)[0], alpha)

    expansion = [None] * 256
    result = bytearray()
    for packed in source:
        run = expansion[packed]
        if run is None:
            run = b"".join(pixel(packed >> (n * bits)) for n in range(per_byte))
            expansion[packed] = run
        result.extend(run)
    return bytes(result)


def _block_colours(palette, descriptor, pad_missing_blocks):
    # Descriptor offsets are in four-byte units, not palette indices.
    address = 4 * (descriptor & 0x3FFF)
    mode = descriptor >> 14
    count = (3, 2, 4, 2)[mode]
    if address + 2 * count > len(palette) and not pad_missing_blocks:
        raise TextureError("Compressed block palette outside source")

    def read(i):
        at = address + 2 * i
        return _WORD.unpack_from(palette, at)[0] if at < len(palette) else 0

    a, b = read(0), read(1)

    def blend(weight):
        # Interpolate before widening. Rounding an eight-bit blend would
        # produce a different colour near a five-bit channel boundary.
        channels = []
        for shift in (0, 5, 10):
            left, right = (a >> shift) & 31, (b >> shift) & 31
            channels.append(_CHANNEL[(left * weight + right * (8 - weight)) >> 3])
        return bytes((*channels, 255))

    third = _rgba(read(2)) if mode in (0, 2) else blend(4 if mode == 1 else 5)
    fourth = _CLEAR if mode < 2 else _rgba(read(3)) if mode == 2 else blend(3)
    return _rgba(a), _rgba(b), third, fourth


def _compressed(source, palette, width, height, descriptor, pad_missing_blocks):
    if len(source) != width * height // 4:
        raise TextureError("Invalid compressed 4x4 payload size")
    if descriptor is None or len(descriptor) != width * height // 8:
        raise TextureError("Invalid compressed block descriptor size")
    result = bytearray(width * height * 4)
    palettes = {}
    for block, (control,) in enumerate(_WORD.iter_unpack(descriptor)):
        colours = palettes.get(control)
        if colours is None:
            colours = _block_colours(palette, control, pad_missing_blocks)
            palettes[control] = colours
        y, x = divmod(block, width // 4)
        at = 16 * (width * y + x)
        for row in range(4):
            indices = source[block * 4 + row]
            result[at:at + 16] = (colours[indices & 3] + colours[(indices >> 2) & 3] +
                                  colours[(indices >> 4) & 3] + colours[indices >> 6])
            at += 4 * width
    return bytes(result)


def decode_texture(source, palette, width, height, fmt, *, zero_transparent=False,
                   retain_zero_rgb=False, descriptor=None, pad_missing_blocks=False):
    """Convert one DS texture to linear RGBA8.

    Formats 1 and 6 contain explicit alpha. Formats 2, 3 and 4 use 2-, 4-
    and 8-bit palette indices. Only these three formats accept a transparent
    index zero, with optional retention of its RGB. Format 5 uses one palette
    descriptor per 4x4 block. Set pad_missing_blocks to substitute black for
    unavailable palette words in these blocks. Format 7 uses direct RGB5A1
    with the opacity bit in the most significant position.
    """
    for size in (width, height):
        if not isinstance(size, int) or not 8 <= size <= 1024 or size & (size - 1):
            raise TextureError("Texture dimension bounds")
    if len(palette) % 2:
        raise TextureError("Odd palette length")
    if not isinstance(zero_transparent, bool) or not isinstance(retain_zero_rgb, bool):
        raise TextureError("Texture alpha policy must be boolean")
    if not isinstance(pad_missing_blocks, bool):
        raise TextureError("Block palette policy must be boolean")
    if fmt == 5:
        return _compressed(source, palette, width, height, descriptor, pad_missing_blocks)
    if fmt not in (1, 2, 3, 4, 6, 7):
        raise TextureError(f"Texture format {fmt}")
    bits = {1: 8, 2: 2, 3: 4, 4: 8, 6: 8, 7: 16}[fmt]
    if len(source) != width * height * bits // 8:
        raise TextureError("Texture byte count does not match dimensions")
    if fmt != 7:
        return _indexed(source, palette, fmt, zero_transparent, retain_zero_rgb)
    result = bytearray()
    for (word,) in _WORD.iter_unpack(source):
        result.extend(_rgba(word) if word & 0x8000 else _CLEAR)
    return bytes(result)
